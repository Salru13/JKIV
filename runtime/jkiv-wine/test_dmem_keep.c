/* jkiv-wine-3 host test for the decommit hysteresis in pw_wine_dmem.c.
 *
 * The console's direct memory is a memfd: allocate hands out pages of it
 * dirty (0xA5, as a real pool would hold old data), map is a shared fixed
 * mapping of the memfd, release fills the pages with 0xA5 again. So a
 * recommit that skipped the zeroing would read 0xA5.
 *
 *   test_dmem_keep trace SEED      op trace of a fixed random sequence (keep never on);
 *                                  built against the original and the patched source, the
 *                                  traces must be identical (off = identical)
 *   test_dmem_keep trace0 SEED     same, after pw_wine_dmem_keep_config(cap 0)
 *   test_dmem_keep func            functional checks with keep on
 *   test_dmem_keep fuzz SEED N     random ops against a shadow model, keep on
 *   test_dmem_keep threads         4 threads, keep on, real clock, short age
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "pw_wine_dmem.h"
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define PAGE ((size_t)16384)
#define REGION ((size_t)64 << 20)
#define PHYS ((size_t)256 << 20)
#define NPHYS (PHYS / PAGE)
#define MIB ((size_t)1 << 20)

static int memfd;
static unsigned char phys_used[NPHYS];
static size_t phys_in_use; /* pages */
static uint64_t n_alloc, n_map;
static uintptr_t base;
static FILE *trace;
static unsigned char dirt[PAGE];

static void fail(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "FAIL: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(1);
}

static void tr(const char *op, uintptr_t a, size_t b, long x)
{
    if (trace) fprintf(trace, "%s %lx %zx %ld\n", op, (unsigned long)(a ? a - base : 0), b, x);
}

static int host_prot(unsigned p)
{
    return (p & 1 ? PROT_READ : 0) | (p & 2 ? PROT_WRITE : 0) | (p & 4 ? PROT_EXEC : 0);
}

static int op_reserve(void *c, uintptr_t a, size_t b)
{
    (void)c;
    tr("reserve", a, b, 0);
    return mmap((void *)a, b, PROT_NONE, MAP_FIXED | MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0) != (void *)a;
}
static int op_allocate(void *c, size_t b, int64_t *off)
{
    size_t n = b / PAGE, run = 0;
    (void)c;
    for (size_t i = 0; i < NPHYS; i++) {
        run = phys_used[i] ? 0 : run + 1;
        if (run == n) {
            size_t first = i + 1 - n;
            memset(&phys_used[first], 1, n);
            phys_in_use += n;
            n_alloc++;
            *off = (int64_t)(first * PAGE);
            tr("allocate", 0, b, *off);
            return 0;
        }
    }
    tr("allocate-fail", 0, b, 0);
    return -1;
}
static int op_map(void *c, uintptr_t a, size_t b, int64_t off)
{
    (void)c;
    n_map++;
    tr("map", a, b, off);
    return mmap((void *)a, b, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_SHARED, memfd, off) != (void *)a;
}
static int op_protect(void *c, uintptr_t a, size_t b, unsigned p)
{
    (void)c;
    tr("protect", a, b, p);
    return mprotect((void *)a, b, host_prot(p));
}
static int op_unmap(void *c, uintptr_t a, size_t b)
{
    (void)c;
    tr("unmap", a, b, 0);
    return munmap((void *)a, b);
}
static int op_release(void *c, int64_t off, size_t b)
{
    (void)c;
    tr("release", 0, b, off);
    for (size_t i = 0; i < b / PAGE; i++) {
        size_t p = (size_t)off / PAGE + i;
        if (!phys_used[p]) fail("release of free page %zu", p);
        phys_used[p] = 0;
        if (pwrite(memfd, dirt, PAGE, (off_t)(p * PAGE)) != (ssize_t)PAGE) fail("pwrite");
    }
    phys_in_use -= b / PAGE;
    return 0;
}

static const PwWineDmemOps ops = { NULL, PAGE, op_reserve, op_allocate, op_map, op_protect, op_unmap, op_release };
static PwWineDmem dmem;
static PwWineDmemRun runs[4096];

#ifdef ORIG
static int decommit(uintptr_t a, size_t b) { return pw_wine_dmem_replace(&dmem, a, b, 0); }
#else
static int decommit(uintptr_t a, size_t b) { return pw_wine_dmem_decommit(&dmem, a, b); }
#endif

static void setup(void)
{
    void *r;
    memfd = memfd_create("phys", 0);
    if (memfd < 0 || ftruncate(memfd, (off_t)PHYS)) fail("memfd");
    memset(dirt, 0xA5, sizeof(dirt));
    for (size_t p = 0; p < NPHYS; p++)
        if (pwrite(memfd, dirt, PAGE, (off_t)(p * PAGE)) != (ssize_t)PAGE) fail("pwrite");
    r = mmap(NULL, REGION + PAGE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (r == MAP_FAILED) fail("mmap region");
    base = ((uintptr_t)r + PAGE - 1) & ~(PAGE - 1);
    if (pw_wine_dmem_init(&dmem, &ops, runs, 4096, 1)) fail("init");
    if (pw_wine_dmem_add_region(&dmem, base, REGION, 1)) fail("region");
}

/* Kernel view of [a, +b): every page has perms like "rw-" and sharing s/p. */
__attribute__((unused)) static void check_perms(uintptr_t a, size_t b, const char *want)
{
    char line[512];
    FILE *f = fopen("/proc/self/maps", "r");
    uintptr_t at = a;
    if (!f) fail("maps");
    while (at < a + b && fgets(line, sizeof(line), f)) {
        unsigned long lo, hi;
        char perms[8];
        if (sscanf(line, "%lx-%lx %7s", &lo, &hi, perms) != 3) continue;
        if (hi <= at || lo > at) continue;
        if (strncmp(perms, want, strlen(want))) {
            fclose(f);
            fail("perms at +%lx: %s, want %s", (unsigned long)(at - base), perms, want);
        }
        at = hi;
    }
    fclose(f);
    if (at < a + b) fail("perms: range +%lx not mapped", (unsigned long)(a - base));
}

static void check_fill(uintptr_t a, size_t b, unsigned char v)
{
    const unsigned char *p = (const unsigned char *)a;
    for (size_t i = 0; i < b; i++)
        if (p[i] != v) fail("byte at +%lx is %02x, want %02x", (unsigned long)(a + i - base), p[i], v);
}

#ifndef ORIG
static uint64_t fake_now;
static uint64_t now_fake(void) { return fake_now; }
static uint64_t now_real(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

/* Every page of physical memory in use is backed or kept. */
static void check_accounting(void)
{
    PwWineDmemStats s;
    PwWineDmemKeepStats k;
    pw_wine_dmem_stats(&dmem, &s);
    pw_wine_dmem_keep_stats(&dmem, &k);
    if (phys_in_use * PAGE != s.backed_bytes + k.total)
        fail("accounting: phys %zu != backed %llu + kept %llu", phys_in_use * PAGE,
             (unsigned long long)s.backed_bytes, (unsigned long long)k.total);
}
#endif

/* --- trace: a fixed random sequence, keep never configured ---------- */
static uint64_t rng;
static uint64_t rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return rng;
}

static void random_range(size_t span_pages, uintptr_t *a, size_t *b)
{
    size_t first = rnd() % span_pages, n = 1 + rnd() % 96;
    if (first + n > span_pages) n = span_pages - first;
    *a = base + first * PAGE;
    *b = n * PAGE;
}

/* Committed-page shadow for the fuzz and trace runs. */
static unsigned char committed[REGION / PAGE], content[REGION / PAGE], prot_of[REGION / PAGE];

static void shadow_set(uintptr_t a, size_t b, int c, unsigned char v, unsigned char p)
{
    for (size_t i = (a - base) / PAGE; i < (a - base + b) / PAGE; i++) { committed[i] = c; content[i] = v; prot_of[i] = p; }
}

static void verify_shadow(size_t span_pages, int full)
{
    for (size_t i = 0; i < span_pages; i++) {
        if (!committed[i] || !(prot_of[i] & 1)) continue;
        if (full) check_fill(base + i * PAGE, PAGE, content[i]);
        else check_fill(base + i * PAGE + (rnd() % PAGE), 1, content[i]);
    }
}

/* One random operation on the first span_pages pages, mirrored in the
 * shadow. Writes need the pages read-write. */
static void random_op(size_t span_pages)
{
    uintptr_t a;
    size_t b;
    int kind = (int)(rnd() % 7);

    random_range(span_pages, &a, &b);
    if (kind == 6 && rnd() % 3) kind = (int)(rnd() % 2) ? 2 : 3; /* big decommits: favour reuse */
    switch (kind) {
    case 0: /* commit RW by fixed map */
        if (pw_wine_dmem_replace(&dmem, a, b, 3)) fail("replace rw");
        shadow_set(a, b, 1, 0, 3);
        break;
    case 1: /* commit R by fixed map */
        if (pw_wine_dmem_replace(&dmem, a, b, 1)) fail("replace r");
        shadow_set(a, b, 1, 0, 1);
        break;
    case 2: /* decommit */
        if (decommit(a, b)) fail("decommit");
        shadow_set(a, b, 0, 0, 0);
        break;
    case 3: { /* mprotect commit RW: reserved pages become zero, others keep */
        if (pw_wine_dmem_protect(&dmem, a, b, 3)) fail("protect rw");
        for (size_t i = (a - base) / PAGE; i < (a - base + b) / PAGE; i++) {
            if (!committed[i]) { committed[i] = 1; content[i] = 0; }
            prot_of[i] = 3;
        }
        break;
    }
    case 4: { /* write a pattern to the read-write pages */
        unsigned char v = (unsigned char)(1 + rnd() % 200);
        for (size_t i = (a - base) / PAGE; i < (a - base + b) / PAGE; i++)
            if (committed[i] && prot_of[i] == 3) { memset((void *)(base + i * PAGE), v, PAGE); content[i] = v; }
        break;
    }
    case 5: { /* protect to R or none: commits reserved pages only if nonzero */
        unsigned p = rnd() % 2;
        if (pw_wine_dmem_protect(&dmem, a, b, p)) fail("protect %u", p);
        for (size_t i = (a - base) / PAGE; i < (a - base + b) / PAGE; i++) {
            if (!committed[i] && p) { committed[i] = 1; content[i] = 0; }
            if (committed[i]) prot_of[i] = (unsigned char)p;
        }
        break;
    }
    case 6: /* release (munmap path: replace 0, never kept) */
        if (pw_wine_dmem_replace(&dmem, a, b, 0)) fail("release");
        shadow_set(a, b, 0, 0, 0);
        break;
    }
}

static int run_trace(uint64_t seed, int cfg0)
{
    char name[64];
    snprintf(name, sizeof(name), "/dev/stdout");
    trace = fopen(name, "w");
    setup();
#ifndef ORIG
    if (cfg0) pw_wine_dmem_keep_config(&dmem, 0, 0, NULL);
#else
    (void)cfg0;
#endif
    rng = seed;
    for (int n = 0; n < 4000; n++) {
        random_op(1024);
        if (n % 97 == 0) verify_shadow(1024, 1);
    }
    verify_shadow(1024, 1);
    fprintf(trace, "phys %zu\n", phys_in_use);
    fclose(trace);
    return 0;
}

#ifndef ORIG
static PwWineDmemKeepStats ks(void)
{
    PwWineDmemKeepStats k;
    pw_wine_dmem_keep_stats(&dmem, &k);
    return k;
}

static int run_func(void)
{
    uintptr_t A, B, C;
    uint64_t a0, m0;

    setup();
    pw_wine_dmem_keep_config(&dmem, 64 * MIB, 2000, now_fake);
    A = base + 4 * MIB; B = base + 8 * MIB; C = base + 12 * MIB;

    /* 1. decommit + recommit by fixed map: no allocate/map, zero, rw. */
    if (pw_wine_dmem_replace(&dmem, A, MIB, 3)) fail("commit A");
    memset((void *)A, 0x11, MIB);
    if (decommit(A, MIB)) fail("decommit A");
    if (ks().kept != 1 || ks().total != MIB) fail("A not kept");
    check_perms(A, MIB, "---");
    if (pw_wine_dmem_backed(&dmem, A, MIB)) fail("kept counted as backed");
    check_accounting();
    a0 = n_alloc; m0 = n_map;
    if (pw_wine_dmem_replace(&dmem, A, MIB, 3)) fail("recommit A");
    if (n_alloc != a0 || n_map != m0) fail("recommit A allocated");
    if (ks().reuses != 1 || ks().total) fail("A not reused");
    check_fill(A, MIB, 0);
    check_perms(A, MIB, "rw-");
    if (pw_wine_dmem_backed(&dmem, A, MIB) != MIB) fail("A not backed");
    check_accounting();

    /* 2. recommit by mprotect, read-only. */
    memset((void *)A, 0x22, MIB);
    if (decommit(A, MIB)) fail("decommit A2");
    if (pw_wine_dmem_protect(&dmem, A, MIB, 1)) fail("protect A r");
    if (n_alloc != a0 || n_map != m0) fail("protect recommit allocated");
    check_fill(A, MIB, 0);
    check_perms(A, MIB, "r--");
    check_accounting();

    /* 3. partial recommit, then release of the whole: all given back. */
    if (pw_wine_dmem_protect(&dmem, A, MIB, 3)) fail("protect A rw");
    memset((void *)A, 0x33, MIB);
    if (decommit(A, MIB)) fail("decommit A3");
    if (pw_wine_dmem_replace(&dmem, A + 256 * 1024, 256 * 1024, 3)) fail("partial");
    check_fill(A + 256 * 1024, 256 * 1024, 0);
    check_perms(A, 256 * 1024, "---");
    check_perms(A + 512 * 1024, 512 * 1024, "---");
    if (ks().total != 768 * 1024 || ks().entries != 2) fail("partial split %llu/%u", (unsigned long long)ks().total, ks().entries);
    check_accounting();
    if (pw_wine_dmem_replace(&dmem, A, MIB, 0)) fail("release A");
    if (ks().total || ks().entries) fail("release left kept");
    if (pw_wine_dmem_backed(&dmem, A, MIB)) fail("release left backed");
    check_accounting();

    /* 4. a commit that spans kept and reserved pages: kept part reused, rest fresh. */
    if (pw_wine_dmem_replace(&dmem, A, MIB, 3)) fail("commit A4");
    memset((void *)A, 0x44, MIB);
    if (decommit(A, MIB)) fail("decommit A4");
    a0 = n_alloc;
    if (pw_wine_dmem_protect(&dmem, A - MIB, 2 * MIB + MIB, 3)) fail("protect span");
    check_fill(A - MIB, 3 * MIB, 0);
    if (ks().total) fail("span left kept");
    if (n_alloc != a0 + 2) fail("span allocations %llu", (unsigned long long)(n_alloc - a0));
    check_accounting();
    if (pw_wine_dmem_replace(&dmem, A - MIB, 3 * MIB, 0)) fail("release span");

    /* 5. small decommit: not kept. */
    if (pw_wine_dmem_replace(&dmem, B, 32 * 1024, 3)) fail("commit small");
    if (decommit(B, 32 * 1024)) fail("decommit small");
    if (ks().total) fail("small kept");
    check_perms(B, 32 * 1024, "---p");
    check_accounting();

    /* 6. cap: 2 MiB, three 1 MiB decommits: oldest evicted. */
    pw_wine_dmem_keep_config(&dmem, 2 * MIB, 2000, now_fake);
    for (int i = 0; i < 3; i++) {
        if (pw_wine_dmem_replace(&dmem, C + (size_t)i * 2 * MIB, MIB, 3)) fail("commit c%d", i);
        fake_now += 10;
        if (decommit(C + (size_t)i * 2 * MIB, MIB)) fail("decommit c%d", i);
        if (ks().total > 2 * MIB) fail("over cap");
        check_accounting();
    }
    if (ks().evictions != 1 || ks().total != 2 * MIB) fail("cap evictions %llu", (unsigned long long)ks().evictions);
    check_perms(C, MIB, "---p"); /* the oldest: reserved again */
    check_perms(C + 2 * MIB, MIB, "---s");
    /* decommit bigger than the cap: not kept */
    if (pw_wine_dmem_replace(&dmem, B, 3 * MIB, 3)) fail("commit big");
    if (decommit(B, 3 * MIB)) fail("decommit big");
    if (ks().total != 2 * MIB) fail("big kept");
    check_accounting();

    /* 7. age: everything kept goes back on the next call after max_age. */
    fake_now += 2001;
    if (pw_wine_dmem_protect(&dmem, B, PAGE, 0)) fail("tick");
    if (ks().total || ks().expiries != 2) fail("age %llu", (unsigned long long)ks().expiries);
    check_perms(C, 6 * MIB, "---p");
    check_accounting();

    /* 8. a caller's mapping over a kept range: released, not unmapped. */
    if (pw_wine_dmem_replace(&dmem, A, MIB, 3)) fail("commit A8");
    if (decommit(A, MIB)) fail("decommit A8");
    if (mmap((void *)A, MIB, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != (void *)A) fail("caller map");
    memset((void *)A, 0x55, MIB);
    if (pw_wine_dmem_adopt(&dmem, A, MIB)) fail("adopt");
    if (ks().total) fail("adopt left kept");
    check_fill(A, MIB, 0x55);
    check_perms(A, MIB, "rw-p");
    check_accounting();
    if (pw_wine_dmem_replace(&dmem, A, MIB, 0)) fail("release A8");

    /* 9. turning keep off gives everything back. */
    if (pw_wine_dmem_replace(&dmem, C, MIB, 3)) fail("commit c9");
    if (decommit(C, MIB)) fail("decommit c9");
    pw_wine_dmem_keep_config(&dmem, 0, 0, NULL);
    if (ks().total) fail("off left kept");
    check_perms(C, MIB, "---p");
    check_accounting();
    printf("func OK (reuses %s)\n", "checked");
    return 0;
}

static int run_fuzz(uint64_t seed, int n)
{
    setup();
    pw_wine_dmem_keep_config(&dmem, 3 * MIB, 400, now_fake);
    rng = seed;
    for (int i = 0; i < n; i++) {
        random_op(2048);
        fake_now += rnd() % 8;
        if (ks().total > 3 * MIB) fail("over cap at op %d", i);
        check_accounting();
        if (i % 50 == 0) verify_shadow(2048, i % 500 == 0);
    }
    verify_shadow(2048, 1);
    printf("fuzz OK seed %llu: kept %llu reuses %llu evictions %llu expiries %llu peak %llu\n",
           (unsigned long long)seed, (unsigned long long)ks().kept, (unsigned long long)ks().reuses,
           (unsigned long long)ks().evictions, (unsigned long long)ks().expiries,
           (unsigned long long)ks().peak_total);
    if (!ks().reuses || !ks().evictions || !ks().expiries) fail("fuzz did not exercise keep");
    return 0;
}

static void *worker(void *arg)
{
    uintptr_t a = base + (uintptr_t)arg * 8 * MIB;
    unsigned seed = (unsigned)(uintptr_t)arg * 7919u + 1;
    for (int n = 0; n < 1500; n++) {
        size_t b = (size_t)(1 + rand_r(&seed) % 64) * PAGE;
        unsigned char *p = (unsigned char *)a;
        if (rand_r(&seed) % 2) {
            if (pw_wine_dmem_replace(&dmem, a, b, 3)) fail("t replace");
        } else {
            if (pw_wine_dmem_protect(&dmem, a, b, 3)) fail("t protect");
        }
        for (size_t i = 0; i < b; i += 4093) if (p[i]) fail("t not zero at %zu", i);
        if (p[b - 1]) fail("t not zero at end");
        memset(p, 0x77, b);
        if (decommit(a, b)) fail("t decommit");
    }
    return NULL;
}

static int run_threads(void)
{
    pthread_t t[4];
    setup();
    pw_wine_dmem_keep_config(&dmem, 2 * MIB, 1000000, now_real); /* 1 ms, 2 MiB: threads evict each other */
    for (uintptr_t i = 0; i < 4; i++) pthread_create(&t[i], NULL, worker, (void *)i);
    for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    check_accounting();
    printf("threads OK: kept %llu reuses %llu evictions %llu expiries %llu\n",
           (unsigned long long)ks().kept, (unsigned long long)ks().reuses,
           (unsigned long long)ks().evictions, (unsigned long long)ks().expiries);
    if (!ks().reuses || !ks().evictions) fail("threads did not reuse and evict");
    return 0;
}
#endif

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "trace")) return run_trace(strtoull(argv[2], NULL, 10), 0);
#ifndef ORIG
    if (argc >= 3 && !strcmp(argv[1], "trace0")) return run_trace(strtoull(argv[2], NULL, 10), 1);
    if (argc >= 2 && !strcmp(argv[1], "func")) return run_func();
    if (argc >= 4 && !strcmp(argv[1], "fuzz")) return run_fuzz(strtoull(argv[2], NULL, 10), atoi(argv[3]));
    if (argc >= 2 && !strcmp(argv[1], "threads")) return run_threads();
#endif
    fprintf(stderr, "usage\n");
    return 2;
}
