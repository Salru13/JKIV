/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* jkiv-wine-2 A2: ntdll side of the blocking fast waits (pw_fastwait.h). Included by server.c inside its
 * WINE_INPROCESS_SERVER block, after pw258_sync_spin.inc, so it can use that file's static slot helpers.
 *
 * Default OFF. On only with PW_FASTWAIT=1 in the environment (a profile env line), or a file
 * <config_dir>/pw_fastwait holding "1" (same reader as pw_mutex_fast). Off = no user-space sleep, ever:
 * the waker hooks then cost one fence and one load per fast set/release, and nothing else changes.
 *
 * At switch-on, a self-test on a helper thread checks that libkernel's _umtx_op honours a 2 ms relative
 * timeout and a wake. If it does not answer within 250 ms, A2 stays off (logged), so a platform surprise
 * cannot turn into a hang. */

extern int _umtx_op(void *obj, int op, unsigned long val, void *uaddr, void *uaddr2);
/* The ops and the timeout layout the console already answers (orbis-compat sys/umtx.h measurement and
 * native264 pw_orbis_alert_umtx.h): WAIT_UINT 11 / WAKE 3, struct _umtx_time with its size in uaddr,
 * flags 0 = a relative duration, so no clock numbering is involved. */
#define PW_FW_UMTX_WAIT_UINT 11
#define PW_FW_UMTX_WAKE 3
struct pw_fw_umtx_time { struct timespec timeout; uint32_t flags; uint32_t clockid; };

static inline int64_t pw_fw_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 10000000 + t.tv_nsec / 100;
}

static inline void pw_fw_os_wait(uint32_t *addr, uint32_t expect, int64_t rel)
{
    struct pw_fw_umtx_time t;
    t.timeout.tv_sec = rel / 10000000;
    t.timeout.tv_nsec = (rel % 10000000) * 100;
    t.flags = 0;
    t.clockid = 0;
    _umtx_op(addr, PW_FW_UMTX_WAIT_UINT, expect, (void *)(uintptr_t)sizeof(t), &t);
}

static inline void pw_fw_os_wake(uint32_t *addr)
{
    _umtx_op(addr, PW_FW_UMTX_WAKE, 0x7fffffff, NULL, NULL);
}

#define PW_FW_OS_WAIT(a, v, r) pw_fw_os_wait(a, v, r)
#define PW_FW_OS_WAKE(a) pw_fw_os_wake(a)
#define PW_FW_NOW() pw_fw_now()
#include "pw_fastwait.h"

static int pw_fw_on;            /* set once in server_init_process, before any guest thread waits */
static uint32_t pw_fw_gseq;     /* WaitAny sequence of this module */
static uint64_t pw_fw_stat_sleep_ok, pw_fw_stat_timeout, pw_fw_stat_slow, pw_fw_stat_slice;

struct pw_fw_probe { uint32_t word; int64_t elapsed; int done; };

static void *pw_fw_probe_thread(void *arg)
{
    struct pw_fw_probe *p = arg;
    int64_t t0 = pw_fw_now();
    pw_fw_os_wait(&p->word, 0, 20000); /* 2 ms; nobody wakes it */
    p->elapsed = pw_fw_now() - t0;
    __atomic_store_n(&p->done, 1, __ATOMIC_RELEASE);
    return NULL;
}

/* 1 = timed wait slept about 2 ms and returned on its own; 0 = anything else (A2 stays off) */
static int pw_fw_selftest(int64_t *elapsed)
{
    static struct pw_fw_probe probe; /* static: a helper that never returns must not touch a dead frame */
    pthread_t thread;
    int i;
    *elapsed = -1;
    if (pthread_create(&thread, NULL, pw_fw_probe_thread, &probe)) return 0;
    for (i = 0; i < 250 && !__atomic_load_n(&probe.done, __ATOMIC_ACQUIRE); i++) usleep(1000);
    if (!__atomic_load_n(&probe.done, __ATOMIC_ACQUIRE))
    {
        __atomic_store_n(&probe.word, 1, __ATOMIC_SEQ_CST);
        pw_fw_os_wake(&probe.word);
        pthread_detach(thread);
        return 0;
    }
    pthread_join(thread, NULL);
    *elapsed = probe.elapsed;
    return probe.elapsed >= 10000 && probe.elapsed < 1000000; /* 1 ms .. 100 ms */
}

static void pw_fw_init(void)
{
    int64_t elapsed = -1;
    int want = shared_sync_backend && server_mutex_switch_enabled("PW_FASTWAIT", "pw_fastwait", 0);
    pw_fw_on = want && pw_fw_selftest(&elapsed);
    fprintf(stderr, "jkiv-fastwait: %s (requested=%d selftest_us=%lld)\n", pw_fw_on ? "on" : "off", want,
            (long long)(elapsed < 0 ? -1 : elapsed / 10));
}

/* The cached cell of a shared event/semaphore this thread may wait on, or NULL (= ordinary path). */
static struct pw_sync_word *pw_fw_cell(HANDLE handle)
{
    struct thread_data *data = get_thread_data();
    obj_handle_t h = wine_server_obj_handle(handle);
    uintptr_t *slot, value;
    sigset_t sigset;

    if (!data->tid || !pw_sync_backend_ready(shared_sync_backend)) return NULL;
    slot = shared_sync_slot(h, 0);
    value = slot ? __atomic_load_n(slot, __ATOMIC_ACQUIRE) : 0;
    if (!value)
    {
        server_enter_uninterrupted_section(&fd_cache_mutex, &sigset);
        value = shared_sync_fill(data, h);
        server_leave_uninterrupted_section(&fd_cache_mutex, &sigset);
    }
    if (!value || value == PW_SYNC_SLOT_NEGATIVE || !(value & PW_SYNC_SLOT_SYNCHRONIZE)) return NULL;
    return pw_sync_slot_word(value);
}

static void pw_fw_count(uint64_t *stat)
{
    uint64_t n = __atomic_add_fetch(stat, 1, __ATOMIC_RELAXED);
    if (!(n & 0xffff))
        ERR("JKIV_FASTWAIT ok=%llu timeout=%llu slow=%llu slice=%llu\n",
            (unsigned long long)__atomic_load_n(&pw_fw_stat_sleep_ok, __ATOMIC_RELAXED),
            (unsigned long long)__atomic_load_n(&pw_fw_stat_timeout, __ATOMIC_RELAXED),
            (unsigned long long)__atomic_load_n(&pw_fw_stat_slow, __ATOMIC_RELAXED),
            (unsigned long long)__atomic_load_n(&pw_fw_stat_slice, __ATOMIC_RELAXED));
}

/* Non-alertable WaitForSingleObject / WaitForMultipleObjects(WaitAny) when every handle is a cached shared
 * event or semaphore. Returns the wait status, or STATUS_NOT_IMPLEMENTED with *server_timeout set to the
 * timeout the ordinary server wait must use (the remaining part of a relative timeout). WaitAll, alertable
 * waits, mutexes (incl. abandoned), named/other objects and mixed sets always take the server path. */
unsigned int server_fast_wait(DWORD count, const HANDLE *handles, const LARGE_INTEGER *timeout,
                              LARGE_INTEGER *remaining, const LARGE_INTEGER **server_timeout)
{
    struct pw_sync_word *cells[64];
    union select_op select_op;
    LARGE_INTEGER zero, now_sys;
    int64_t deadline, now;
    unsigned int i, idx = 0, ret;
    int r;

    *server_timeout = timeout;
    if (!pw_fw_on || !count || count > 64) return STATUS_NOT_IMPLEMENTED;
    if (timeout && !timeout->QuadPart) return STATUS_NOT_IMPLEMENTED; /* a poll: the try already ran */
    for (i = 0; i < count; i++)
        if (!(cells[i] = pw_fw_cell(handles[i]))) return STATUS_NOT_IMPLEMENTED;
    now = pw_fw_now();
    if (!timeout) deadline = PW_FW_INFINITE;
    else if (timeout->QuadPart < 0) deadline = now - timeout->QuadPart;
    else
    {
        NtQuerySystemTime(&now_sys);
        deadline = now + (timeout->QuadPart > now_sys.QuadPart ? timeout->QuadPart - now_sys.QuadPart : 0);
    }
    for (;;)
    {
        r = count == 1 ? pw_fw_wait_one(cells[0], deadline)
                       : pw_fw_wait_any(cells, count, deadline, &pw_fw_gseq, &idx);
        if (r == PW_FW_ACQUIRED) { pw_fw_count(&pw_fw_stat_sleep_ok); return STATUS_WAIT_0 + idx; }
        if (r == PW_FW_TIMEOUT) { pw_fw_count(&pw_fw_stat_timeout); return STATUS_TIMEOUT; }
        if (r != PW_FW_SLICE) break;
        /* every 100 ms of sleep: one zero-timeout server wait, which also runs pending system APCs */
        pw_fw_count(&pw_fw_stat_slice);
        zero.QuadPart = 0;
        select_op.wait.op = SELECT_WAIT;
        for (i = 0; i < count; i++) select_op.wait.handles[i] = wine_server_obj_handle(handles[i]);
        ret = server_wait(&select_op, offsetof(union select_op, wait.handles[count]), SELECT_INTERRUPTIBLE, &zero);
        if (ret != STATUS_TIMEOUT) return ret;
    }
    pw_fw_count(&pw_fw_stat_slow);
    if (timeout && timeout->QuadPart < 0)
    {
        now = pw_fw_now();
        remaining->QuadPart = -(deadline > now ? deadline - now : 0);
        *server_timeout = remaining;
    }
    return STATUS_NOT_IMPLEMENTED;
}

/* waker hook, called after a successful fast SetEvent/ReleaseSemaphore (not ResetEvent). When nobody
 * sleeps (always, while A2 is off) this is one fence and one load. */
static void pw_fw_signal_hook(struct pw_sync_word *cell, int manual_set)
{
    pw_fw_wake2(cell, manual_set);
}
