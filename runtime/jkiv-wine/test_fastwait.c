/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Host tests for pw_fastwait.h (jkiv-wine-2 A2). Linux futex stands in for libkernel _umtx_op.
 * A small model of the in-process server (one lock, freeze/adopt, queue, reconcile/publish), as in
 * server/event.c, provides the SLOW path. Build/run: bash run_tests.sh (plain, -fsanitize=thread,
 * -fsanitize=address,undefined).
 * The slice is set very long here, so a lost wakeup HANGS (the watchdog then fails the test) instead of
 * being hidden by the 100 ms slice. */
#define _GNU_SOURCE
#include <errno.h>
#include <linux/futex.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

static int64_t now100(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 10000000 + t.tv_nsec / 100;
}
static atomic_long os_waits, os_wakes;
static void os_wait(uint32_t *a, uint32_t v, int64_t rel)
{
    struct timespec ts = { rel / 10000000, (rel % 10000000) * 100 };
    atomic_fetch_add(&os_waits, 1);
    syscall(SYS_futex, a, FUTEX_WAIT_PRIVATE, v, &ts, NULL, 0);
}
static void os_wake(uint32_t *a)
{
    atomic_fetch_add(&os_wakes, 1);
    syscall(SYS_futex, a, FUTEX_WAKE_PRIVATE, 0x7fffffff, NULL, NULL, 0);
}
#define PW_FW_OS_WAIT(a, v, r) os_wait(a, v, r)
#ifdef RED_NO_WAKE /* negative control: wakes dropped -> the watchdog must catch a hang */
#define PW_FW_OS_WAKE(a) ((void)(a))
#else
#define PW_FW_OS_WAKE(a) os_wake(a)
#endif
#define PW_FW_NOW() now100()
#ifndef TEST_SLICE
#define TEST_SLICE (600LL * 10000000) /* 10 min: a lost wakeup must hang, not be retried */
#endif
#define PW_FW_SLICE_100NS TEST_SLICE
#include "pw_fastwait.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---------- server model (server/event.c semantics) ---------- */
static pthread_mutex_t srv = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t srv_cv = PTHREAD_COND_INITIALIZER;
struct obj
{
    struct pw_sync_word *cell;
    uint32_t value;   /* server's value while SLOW (adopted snapshot) */
    int queued;       /* server-queued waiters */
};
static int fast_on = 1;

static struct obj *obj_new(uint32_t kind, uint32_t initial, uint32_t max)
{
    struct obj *o = calloc(1, sizeof(*o));
    if (posix_memalign((void **)&o->cell, 64, 64)) abort();
    memset(o->cell, 0, 64);
    pw_sync_word_init(o->cell, kind, initial, max);
    pthread_mutex_lock(&srv);
    o->value = initial;
    pw_sync_word_publish(o->cell, o->value); /* reconcile after creation */
    pw_fw_wake(o->cell);
    pthread_mutex_unlock(&srv);
    return o;
}
static void enter_slow(struct obj *o) /* srv held */
{
    uint32_t snap;
    if (pw_sync_word_freeze(o->cell, &snap)) { o->value = snap; pw_fw_wake(o->cell); }
}
static void reconcile(struct obj *o) /* srv held */
{
    if (!o->queued && pw_sync_word_publish(o->cell, o->value)) pw_fw_wake(o->cell);
}
/* the server select: returns 0 acquired, 1 timeout. deadline in now100 units or INFINITE */
static int server_wait(struct obj *o, int64_t deadline)
{
    int r = 0;
    pthread_mutex_lock(&srv);
    enter_slow(o);
    o->queued++;
    while (!o->value)
    {
        int64_t now = now100();
        if (now >= deadline) { r = 1; break; }
        if (deadline == PW_FW_INFINITE) pthread_cond_wait(&srv_cv, &srv);
        else
        {
            struct timespec ts;
            int64_t rel = deadline - now;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_sec += rel / 10000000; ts.tv_nsec += (rel % 10000000) * 100;
            if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
            pthread_cond_timedwait(&srv_cv, &srv, &ts);
        }
    }
    if (!r && o->cell->kind != PW_SYNC_MANUAL_EVENT) o->value--;
    o->queued--;
    reconcile(o);
    pthread_mutex_unlock(&srv);
    return r;
}
static void server_signal(struct obj *o, int op, uint32_t n) /* op 1 set, 0 reset, 2 release */
{
    pthread_mutex_lock(&srv);
    enter_slow(o);
    if (op == 1) o->value = 1;
    else if (op == 0) o->value = 0;
    else if (o->value + n <= o->cell->maximum) o->value += n;
    pthread_cond_broadcast(&srv_cv);
    reconcile(o);
    pthread_mutex_unlock(&srv);
}

/* ---------- ntdll-side wrappers, as wired in server.c ---------- */
static void nt_set(struct obj *o)
{
    uint32_t old;
    if (pw_sync_word_try_event(o->cell, 1, &old)) { pw_fw_wake2(o->cell, o->cell->kind == PW_SYNC_MANUAL_EVENT); return; }
    server_signal(o, 1, 0);
}
static void nt_reset(struct obj *o)
{
    uint32_t old;
    if (pw_sync_word_try_event(o->cell, 0, &old)) return;
    server_signal(o, 0, 0);
}
static void nt_release(struct obj *o, uint32_t n)
{
    uint32_t old;
    if (pw_sync_word_try_release(o->cell, n, &old)) { pw_fw_wake(o->cell); return; }
    server_signal(o, 2, n);
}
/* 0 acquired, 1 timeout */
static int nt_wait(struct obj *o, int64_t timeout_100ns /* <0 infinite */)
{
    int64_t deadline = timeout_100ns < 0 ? PW_FW_INFINITE : now100() + timeout_100ns;
    if (pw_sync_word_try_wait(o->cell)) return 0;
    if (fast_on)
        for (;;)
        {
            int r = pw_fw_wait_one(o->cell, deadline);
            if (r == PW_FW_ACQUIRED) return 0;
            if (r == PW_FW_TIMEOUT) return 1;
            if (r == PW_FW_SLICE) { if (!server_wait(o, 0)) return 0; continue; }
            break; /* SLOW / INELIGIBLE */
        }
    return server_wait(o, deadline);
}
static uint32_t gseq;
static int nt_wait_any(struct obj **o, unsigned n, int64_t timeout_100ns, unsigned *idx)
{
    struct pw_sync_word *cells[64];
    int64_t deadline = timeout_100ns < 0 ? PW_FW_INFINITE : now100() + timeout_100ns;
    unsigned i;
    for (i = 0; i < n; i++) cells[i] = o[i]->cell;
    for (;;)
    {
        int r = pw_fw_wait_any(cells, n, deadline, &gseq, idx);
        if (r == PW_FW_ACQUIRED) return 0;
        if (r == PW_FW_TIMEOUT) return 1;
        /* model server WaitAny: poll each with zero timeout, then short sleep */
        for (i = 0; i < n; i++) if (!server_wait(o[i], 0)) { *idx = i; return 0; }
        if (now100() >= deadline) return 1;
        usleep(100);
    }
}

/* ---------- watchdog ---------- */
static atomic_int done_flag;
static void *watchdog(void *arg)
{
    int64_t limit = now100() + (int64_t)(long)arg * 10000000;
    while (!atomic_load(&done_flag)) { if (now100() > limit) { printf("FAIL watchdog: hang (lost wakeup?)\n"); fflush(stdout); _exit(3); } usleep(10000); }
    return NULL;
}
static pthread_t wd;
static void wd_start(long sec) { atomic_store(&done_flag, 0); pthread_create(&wd, NULL, watchdog, (void *)sec); }
static void wd_stop(void) { atomic_store(&done_flag, 1); pthread_join(wd, NULL); }

/* ---------- tests ---------- */
static struct obj *ping, *pong;
#define PINGS 100000
static void *ponger(void *a) { (void)a; for (int i = 0; i < PINGS; i++) { nt_wait(ping, -1); nt_set(pong); } return NULL; }
static void test_pingpong(void)
{
    pthread_t t;
    ping = obj_new(PW_SYNC_AUTO_EVENT, 0, 1); pong = obj_new(PW_SYNC_AUTO_EVENT, 0, 1);
    wd_start(60);
    pthread_create(&t, NULL, ponger, NULL);
    for (int i = 0; i < PINGS; i++) { nt_set(ping); nt_wait(pong, -1); }
    pthread_join(t, NULL);
    wd_stop();
    CHECK((uint32_t)pw_sync_word_load(ping->cell) == 0 && (uint32_t)pw_sync_word_load(pong->cell) == 0, "events left set");
    printf("pingpong %d round trips ok (fast=%d, os waits %ld)\n", PINGS, fast_on, atomic_load(&os_waits));
}

static struct obj *sem;
static atomic_long consumed, produced;
#define PER_PRODUCER 50000
static void *producer(void *a) { (void)a; for (int i = 0; i < PER_PRODUCER; ) { uint32_t n = 1 + (i % 3); if (i + n > PER_PRODUCER) n = 1; nt_release(sem, n); atomic_fetch_add(&produced, n); i += n; } return NULL; }
static void *consumer(void *a) { long want = (long)a; for (long i = 0; i < want; i++) { nt_wait(sem, -1); atomic_fetch_add(&consumed, 1); } return NULL; }
static atomic_int stop_noise;
static void *noise(void *a)
{
    struct obj **objs = a; unsigned r = 1;
    while (!atomic_load(&stop_noise))
    {
        r = r * 1103515245 + 12345;
        /* a server op on the object freezes the word, then publishes it: the authority handover A2 must survive */
        pthread_mutex_lock(&srv); enter_slow(objs[r % 2]); pthread_cond_broadcast(&srv_cv); reconcile(objs[r % 2]); pthread_mutex_unlock(&srv);
        usleep(50 + r % 200);
    }
    return NULL;
}
static void test_semaphore(int with_noise)
{
    pthread_t p[3], c[4], nz;
    struct obj *both[2];
    sem = obj_new(PW_SYNC_SEMAPHORE, 0, 1000000);
    atomic_store(&consumed, 0); atomic_store(&produced, 0);
    both[0] = both[1] = sem;
    wd_start(120);
    atomic_store(&stop_noise, 0);
    if (with_noise) pthread_create(&nz, NULL, noise, both);
    for (int i = 0; i < 4; i++) pthread_create(&c[i], NULL, consumer, (void *)(long)(3 * PER_PRODUCER / 4));
    for (int i = 0; i < 3; i++) pthread_create(&p[i], NULL, producer, NULL);
    for (int i = 0; i < 3; i++) pthread_join(p[i], NULL);
    for (int i = 0; i < 4; i++) pthread_join(c[i], NULL);
    atomic_store(&stop_noise, 1);
    if (with_noise) pthread_join(nz, NULL);
    wd_stop();
    pthread_mutex_lock(&srv);
    uint64_t w = pw_sync_word_load(sem->cell);
    uint32_t left = (w & PW_SYNC_WORD_SLOW) ? sem->value : (uint32_t)w;
    pthread_mutex_unlock(&srv);
    CHECK(atomic_load(&consumed) == 3 * PER_PRODUCER && left == 0, "semaphore conservation: consumed %ld left %u", atomic_load(&consumed), left);
    printf("semaphore 3x%d released, 4 consumers, noise=%d: conserved ok\n", PER_PRODUCER, with_noise);
}

static void test_timeouts(void)
{
    struct obj *e = obj_new(PW_SYNC_AUTO_EVENT, 0, 1);
    int64_t t0 = now100();
    CHECK(nt_wait(e, 200000) == 1, "20 ms wait must time out");
    int64_t el = now100() - t0;
    CHECK(el >= 200000 && el < 200000 + 300000, "20 ms timeout took %lld us", (long long)el / 10);
    t0 = now100();
    CHECK(nt_wait(e, 0) == 1, "zero timeout must not block");
    CHECK(now100() - t0 < 50000, "zero timeout blocked");
    nt_set(e);
    CHECK(nt_wait(e, 0) == 0, "signalled zero-timeout wait must succeed");
    CHECK(nt_wait(e, 0) == 1, "auto event must reset after one waiter");
    printf("timeouts ok (20 ms took %lld us)\n", (long long)el / 10);
}

static struct obj *man;
static atomic_int released;
static void *man_waiter(void *a) { (void)a; if (!nt_wait(man, 50000000)) atomic_fetch_add(&released, 1); return NULL; }
static void test_manual_set_reset(void)
{
    pthread_t t[4];
    man = obj_new(PW_SYNC_MANUAL_EVENT, 0, 1);
    atomic_store(&released, 0);
    for (int i = 0; i < 4; i++) pthread_create(&t[i], NULL, man_waiter, NULL);
    /* wait until all four sleep in user space */
    for (int k = 0; k < 2000 && __atomic_load_n(&pw_fw_ext(man->cell)->sleepers, __ATOMIC_SEQ_CST) < 4; k++) usleep(1000);
    CHECK(__atomic_load_n(&pw_fw_ext(man->cell)->sleepers, __ATOMIC_SEQ_CST) == 4, "4 sleepers expected");
    nt_set(man); nt_reset(man); /* SetEvent + ResetEvent back to back: Windows releases all 4 */
    for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    CHECK(atomic_load(&released) == 4, "manual set+reset released %d of 4", atomic_load(&released));
    printf("manual event set+reset releases every sleeper ok (%d/4)\n", atomic_load(&released));
}

static struct obj *any3[3];
static void *any_setter(void *a) { (void)a; usleep(20000); nt_set(any3[2]); return NULL; }
static void test_wait_any(void)
{
    pthread_t t;
    unsigned idx = 99;
    for (int i = 0; i < 3; i++) any3[i] = obj_new(PW_SYNC_AUTO_EVENT, 0, 1);
    wd_start(30);
    pthread_create(&t, NULL, any_setter, NULL);
    CHECK(!nt_wait_any(any3, 3, -1, &idx) && idx == 2, "WaitAny got %u, want 2", idx);
    pthread_join(t, NULL);
    nt_set(any3[1]); nt_set(any3[2]);
    CHECK(!nt_wait_any(any3, 3, 0, &idx) && idx == 1, "WaitAny must take the lowest index, got %u", idx);
    CHECK(!nt_wait_any(any3, 3, 0, &idx) && idx == 2, "then index 2, got %u", idx);
    CHECK(nt_wait_any(any3, 3, 100000, &idx) == 1, "WaitAny with nothing set must time out");
    wd_stop();
    printf("WaitAny: wake on the 3rd, lowest index first, timeout ok\n");
}

/* WaitAny stress: many waiters over 2 objects, setters on both, with server noise */
static struct obj *pair[2];
static atomic_long any_got;
#define ANY_N 20000
static void *any_cons(void *a) { (void)a; unsigned i; for (int k = 0; k < ANY_N; k++) { nt_wait_any(pair, 2, -1, &i); atomic_fetch_add(&any_got, 1); } return NULL; }
static void *any_prod(void *a) { long w = (long)a; for (int k = 0; k < 2 * ANY_N; k++) nt_release(pair[(k + w) & 1], 1); return NULL; }
static void test_wait_any_stress(void)
{
    pthread_t c[4], p[2], nz;
    pair[0] = obj_new(PW_SYNC_SEMAPHORE, 0, 1 << 30); pair[1] = obj_new(PW_SYNC_SEMAPHORE, 0, 1 << 30);
    atomic_store(&any_got, 0); atomic_store(&stop_noise, 0);
    wd_start(120);
    pthread_create(&nz, NULL, noise, pair);
    for (int i = 0; i < 4; i++) pthread_create(&c[i], NULL, any_cons, NULL);
    for (long i = 0; i < 2; i++) pthread_create(&p[i], NULL, any_prod, (void *)i);
    for (int i = 0; i < 2; i++) pthread_join(p[i], NULL);
    for (int i = 0; i < 4; i++) pthread_join(c[i], NULL);
    atomic_store(&stop_noise, 1); pthread_join(nz, NULL);
    wd_stop();
    CHECK(atomic_load(&any_got) == 4 * ANY_N, "WaitAny stress got %ld", atomic_load(&any_got));
    printf("WaitAny stress 4x%d over 2 semaphores with server noise ok\n", ANY_N);
}

static void test_ineligible(void)
{
    struct pw_sync_word *c;
    if (posix_memalign((void **)&c, 64, 64)) abort();
    memset(c, 0, 64);
    c->kind = 0; /* mutexes (and anything else) are never in a sync word: the server keeps them, incl. abandoned */
    CHECK(pw_fw_wait_one(c, 0) == PW_FW_INELIGIBLE, "kind 0 must be ineligible");
    c->kind = 4;
    CHECK(pw_fw_wait_one(c, 0) == PW_FW_INELIGIBLE, "kind 4 must be ineligible");
    struct pw_sync_word *cs[65];
    for (int i = 0; i < 65; i++) cs[i] = c;
    unsigned idx;
    CHECK(pw_fw_wait_any(cs, 65, 0, &gseq, &idx) == PW_FW_INELIGIBLE, "more than 64 objects must be ineligible");
    free(c);
    printf("ineligible kinds (mutex/abandoned stays in the server), >64 objects ok\n");
}

static void test_off_is_inert(void)
{
    long w0 = atomic_load(&os_waits), k0 = atomic_load(&os_wakes);
    fast_on = 0;
    test_pingpong();
    test_semaphore(1);
    fast_on = 1;
    CHECK(atomic_load(&os_waits) == w0 && atomic_load(&os_wakes) == k0,
          "switch off: no user-space sleep or wake may happen (waits %ld wakes %ld)",
          atomic_load(&os_waits) - w0, atomic_load(&os_wakes) - k0);
    printf("switch off: 0 user-space sleeps, 0 wakes ok\n");
}

int main(void)
{
    test_ineligible();
    test_timeouts();
    test_pingpong();
    test_semaphore(0);
    test_semaphore(1);
    test_manual_set_reset();
    test_wait_any();
    test_wait_any_stress();
    test_off_is_inert();
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails != 0;
}
