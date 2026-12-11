/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* jkiv-wine-2 A2: blocking fast waits on the shared sync word (ps5_sync_word.h).
 *
 * Today a non-alertable wait on a shared event/semaphore only TRIES the word once. If the object is not
 * signalled, the wait queues in the in-process server, and the server freezes the word (SLOW) for as long
 * as that waiter is queued, so every SetEvent/ReleaseSemaphore on it also goes through the server. This
 * header lets the waiter SLEEP IN USER SPACE on a per-cell sequence number (umtx/futex) instead, which
 * keeps the word FAST, so the signal side stays a single CAS plus a wake.
 *
 * Authority is unchanged: the word's SLOW bit still hands the object to the server. A user-space sleeper
 * never owns anything; it re-runs the existing one-CAS try_wait after every wake. If it sees SLOW, it
 * leaves and takes the ordinary server path with the remaining timeout. Whoever sets SLOW (the server's
 * freeze) or publishes a new value (the server's reconcile) must call pw_fw_wake, so that no sleeper
 * misses an authority change. The waker side is a fence plus a load when nobody sleeps.
 *
 * Extension state lives in the cell's padding: struct pw_sync_word is 64-byte aligned (64 bytes), and
 * the server memsets the whole cell to 0 at allocation and never touches bytes 16..63. Cells are never
 * freed or reused (ps5_sync_prepare), so a cached pointer stays valid.
 *
 *   bytes 16..19  seq       bumped by every wake that finds a sleeper; the sleep address
 *   bytes 20..23  sleepers  threads between "registered" and "back from sleep" (single + multi)
 *   bytes 24..27  multi     of those, multi-object (WaitAny) sleepers
 *   bytes 28..31  sets      manual-event sets that found a sleeper (Windows releases every thread waiting
 *                           at the moment of SetEvent, even if ResetEvent follows before it runs)
 *   bytes 32..39  gseq      address of the waiting module's global multi seq (set once, never changed)
 *
 * Wakes always go to ALL sleepers of the address. Waking one is unsafe: the chosen sleeper may already be
 * leaving on its own timeout, and the others would keep sleeping on a set event.
 *
 * Platform hooks, which the includer defines before including this file:
 *   PW_FW_OS_WAIT(uint32_t *addr, uint32_t expect, int64_t rel_100ns)  sleep while *addr == expect, for at
 *                                                                       most rel_100ns (> 0); spurious ok
 *   PW_FW_OS_WAKE(uint32_t *addr)                                       wake all sleepers on addr
 *   PW_FW_NOW()                                                         monotonic clock, 100 ns units
 */
#ifndef PW_FASTWAIT_H
#define PW_FASTWAIT_H
#include <stdint.h>
#if defined(__has_include) && __has_include("wine/ps5_sync_word.h")
#include "wine/ps5_sync_word.h"
#else
#include "ps5_sync_word.h"
#endif

#define PW_FW_INFINITE INT64_MAX
/* A sleeper comes back at least this often, so the caller can let the server deliver system APCs
 * (one zero-timeout server wait per slice). */
#ifndef PW_FW_SLICE_100NS
#define PW_FW_SLICE_100NS (100 * 10000)
#endif

enum pw_fw_result { PW_FW_ACQUIRED = 0, PW_FW_TIMEOUT = 1, PW_FW_SLOW = 2, PW_FW_SLICE = 3, PW_FW_INELIGIBLE = 4 };

struct pw_fw_ext
{
    uint32_t seq;
    uint32_t sleepers;
    uint32_t multi;
    uint32_t sets;      /* manual-event sets seen while someone slept: a set releases every waiter */
    uint32_t *gseq;
};
_Static_assert(sizeof(struct pw_sync_word) == 64, "pw_sync_word must stay one 64-byte cell");
_Static_assert(16 + sizeof(struct pw_fw_ext) <= 64, "extension must fit the cell padding");

static inline struct pw_fw_ext *pw_fw_ext(struct pw_sync_word *cell)
{
    return (struct pw_fw_ext *)((char *)cell + 16);
}

/* Waker side: call after a successful fast set/release (ntdll, set_manual = a manual event went 0->1 or
 * stayed 1), and after freeze/publish (server, set_manual = 0). */
static inline void pw_fw_wake2(struct pw_sync_word *cell, int set_manual)
{
    struct pw_fw_ext *x = pw_fw_ext(cell);
    uint32_t *g;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (!__atomic_load_n(&x->sleepers, __ATOMIC_SEQ_CST)) return;
    if (set_manual) __atomic_fetch_add(&x->sets, 1, __ATOMIC_SEQ_CST);
    __atomic_fetch_add(&x->seq, 1, __ATOMIC_SEQ_CST);
    PW_FW_OS_WAKE(&x->seq);
    if (__atomic_load_n(&x->multi, __ATOMIC_SEQ_CST) && (g = __atomic_load_n(&x->gseq, __ATOMIC_ACQUIRE)))
    {
        __atomic_fetch_add(g, 1, __ATOMIC_SEQ_CST);
        PW_FW_OS_WAKE(g);
    }
}

static inline void pw_fw_wake(struct pw_sync_word *cell)
{
    pw_fw_wake2(cell, 0);
}

static inline int pw_fw_eligible(const struct pw_sync_word *cell)
{
    return cell->kind == PW_SYNC_AUTO_EVENT || cell->kind == PW_SYNC_MANUAL_EVENT ||
           cell->kind == PW_SYNC_SEMAPHORE;
}

/* Single object. deadline: absolute PW_FW_NOW() time or PW_FW_INFINITE. */
static inline int pw_fw_wait_one(struct pw_sync_word *cell, int64_t deadline)
{
    struct pw_fw_ext *x = pw_fw_ext(cell);
    int64_t now, rel, slice_end;
    uint64_t w;
    uint32_t s, e;

    if (!pw_fw_eligible(cell)) return PW_FW_INELIGIBLE;
    slice_end = PW_FW_NOW() + PW_FW_SLICE_100NS;
    for (;;)
    {
        s = __atomic_load_n(&x->seq, __ATOMIC_SEQ_CST);
        e = __atomic_load_n(&x->sets, __ATOMIC_SEQ_CST);
        if (pw_sync_word_try_wait(cell)) return PW_FW_ACQUIRED;
        w = pw_sync_word_load(cell);
        if (w & PW_SYNC_WORD_SLOW) return PW_FW_SLOW;
        if ((uint32_t)w) continue; /* lost a CAS race; the value is still there */
        now = PW_FW_NOW();
        if (now >= deadline) return PW_FW_TIMEOUT;
        if (now >= slice_end) return PW_FW_SLICE;
        rel = (deadline == PW_FW_INFINITE ? slice_end : (deadline < slice_end ? deadline : slice_end)) - now;
        __atomic_fetch_add(&x->sleepers, 1, __ATOMIC_SEQ_CST);
        w = __atomic_load_n(&cell->word, __ATOMIC_SEQ_CST);
        if (!(w & PW_SYNC_WORD_SLOW) && !(uint32_t)w && __atomic_load_n(&x->seq, __ATOMIC_SEQ_CST) == s)
            PW_FW_OS_WAIT(&x->seq, s, rel);
        __atomic_fetch_sub(&x->sleepers, 1, __ATOMIC_SEQ_CST);
        if (cell->kind == PW_SYNC_MANUAL_EVENT && __atomic_load_n(&x->sets, __ATOMIC_SEQ_CST) != e)
            return PW_FW_ACQUIRED;
    }
}

/* WaitAny over n cells (n <= 64). *index = the first cell (lowest index) acquired, as Windows does.
 * gseq: the caller's global multi-wait sequence word (one per module, static). */
static inline int pw_fw_wait_any(struct pw_sync_word *const *cells, unsigned int n, int64_t deadline,
                                 uint32_t *gseq, unsigned int *index)
{
    int64_t now, rel, slice_end;
    unsigned int i;
    uint64_t w;
    uint32_t s, e[64];
    int any;

    if (n > 64) return PW_FW_INELIGIBLE;
    for (i = 0; i < n; i++)
    {
        if (!pw_fw_eligible(cells[i])) return PW_FW_INELIGIBLE;
        if (!__atomic_load_n(&pw_fw_ext(cells[i])->gseq, __ATOMIC_ACQUIRE))
        {
            uint32_t *none = NULL;
            __atomic_compare_exchange_n(&pw_fw_ext(cells[i])->gseq, &none, gseq, 0,
                                        __ATOMIC_RELEASE, __ATOMIC_RELAXED);
        }
        if (__atomic_load_n(&pw_fw_ext(cells[i])->gseq, __ATOMIC_ACQUIRE) != gseq) return PW_FW_INELIGIBLE;
    }
    slice_end = PW_FW_NOW() + PW_FW_SLICE_100NS;
    for (;;)
    {
        s = __atomic_load_n(gseq, __ATOMIC_SEQ_CST);
        any = 0;
        for (i = 0; i < n; i++) e[i] = __atomic_load_n(&pw_fw_ext(cells[i])->sets, __ATOMIC_SEQ_CST);
        for (i = 0; i < n; i++)
        {
            if (pw_sync_word_try_wait(cells[i])) { *index = i; return PW_FW_ACQUIRED; }
            w = pw_sync_word_load(cells[i]);
            if (w & PW_SYNC_WORD_SLOW) return PW_FW_SLOW;
            if ((uint32_t)w) any = 1;
        }
        if (any) continue;
        now = PW_FW_NOW();
        if (now >= deadline) return PW_FW_TIMEOUT;
        if (now >= slice_end) return PW_FW_SLICE;
        rel = (deadline == PW_FW_INFINITE ? slice_end : (deadline < slice_end ? deadline : slice_end)) - now;
        for (i = 0; i < n; i++)
        {
            __atomic_fetch_add(&pw_fw_ext(cells[i])->multi, 1, __ATOMIC_SEQ_CST);
            __atomic_fetch_add(&pw_fw_ext(cells[i])->sleepers, 1, __ATOMIC_SEQ_CST);
        }
        for (i = 0; i < n; i++)
        {
            w = __atomic_load_n(&cells[i]->word, __ATOMIC_SEQ_CST);
            if ((w & PW_SYNC_WORD_SLOW) || (uint32_t)w) break;
        }
        if (i == n && __atomic_load_n(gseq, __ATOMIC_SEQ_CST) == s) PW_FW_OS_WAIT(gseq, s, rel);
        for (i = 0; i < n; i++)
        {
            __atomic_fetch_sub(&pw_fw_ext(cells[i])->sleepers, 1, __ATOMIC_SEQ_CST);
            __atomic_fetch_sub(&pw_fw_ext(cells[i])->multi, 1, __ATOMIC_SEQ_CST);
        }
        for (i = 0; i < n; i++)
            if (cells[i]->kind == PW_SYNC_MANUAL_EVENT &&
                __atomic_load_n(&pw_fw_ext(cells[i])->sets, __ATOMIC_SEQ_CST) != e[i])
            { *index = i; return PW_FW_ACQUIRED; }
    }
}
#endif
