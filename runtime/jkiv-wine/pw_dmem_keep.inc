/* jkiv-wine-3 decommit hysteresis (PW_DECOMMIT_KEEP), inserted into
 * pw_wine_dmem.c by apply_keep.py.
 *
 * A decommit of >= 64 KiB that lies inside one direct-memory run keeps its
 * direct memory mapped with no access, for at most keep.max_age and at most
 * keep.cap bytes in total, instead of unmapping and releasing it. A later
 * commit of a range inside one kept entry (anonymous fixed map or mprotect
 * of reserved pages) only changes the protection and zeroes the pages: no
 * allocate, no map. Any other use of a kept range (munmap, a caller's
 * mapping, a commit that is not inside one entry) gives the direct memory
 * back first, exactly as the decommit would have done.
 *
 * Off (keep.cap == 0, the default): keep_on() is false and every entry
 * point runs the original code only. All of it runs under the module lock. */
enum { KEEP_SLOTS = 256, KEEP_MIN = 64 * 1024 };
typedef struct KeepEntry { uintptr_t address; size_t bytes; int64_t offset; uint64_t since; } KeepEntry;
static struct {
    PwWineDmem *owner;
    size_t cap, total;
    uint64_t max_age;
    uint64_t (*now)(void);
    unsigned count;
    KeepEntry e[KEEP_SLOTS];
    PwWineDmemKeepStats stats;
} keep;

static int keep_on(const PwWineDmem *d) { return keep.cap && keep.owner == d; }

static void keep_remove(unsigned i)
{
    keep.e[i] = keep.e[--keep.count];
}

/* Return kept direct memory: unmapped and reserved again when still
 * mapped, then released. */
static void keep_return(PwWineDmem *d, uintptr_t address, size_t bytes, int64_t offset, int mapped)
{
    if (mapped && d->ops.unmap(d->ops.context, address, bytes)) d->stats.failures++;
    if (d->ops.release(d->ops.context, offset, bytes)) d->stats.failures++;
    else d->stats.releases++;
    if (mapped && d->ops.reserve(d->ops.context, address, bytes)) d->stats.failures++;
    keep.total -= bytes;
    keep.stats.given_back_bytes += bytes;
}

/* Give back [from, to) of entry i (which holds it). The entry keeps its
 * left part; a right part takes a new slot, or is given back too. */
static void keep_give_back(PwWineDmem *d, unsigned i, uintptr_t from, uintptr_t to, int mapped)
{
    KeepEntry e = keep.e[i];
    uintptr_t end = e.address + e.bytes;

    keep_return(d, from, to - from, e.offset + (int64_t)(from - e.address), mapped);
    if (from > e.address) keep.e[i].bytes = from - e.address;
    else keep_remove(i);
    if (to < end) {
        KeepEntry right = { to, end - to, e.offset + (int64_t)(to - e.address), e.since };
        if (keep.count < KEEP_SLOTS) keep.e[keep.count++] = right;
        else keep_return(d, right.address, right.bytes, right.offset, mapped);
    }
}

/* Give back every kept byte inside [low, high). */
static void keep_cut(PwWineDmem *d, uintptr_t low, uintptr_t high, int mapped)
{
    unsigned i = 0;

    while (i < keep.count) {
        KeepEntry e = keep.e[i];
        uintptr_t from = e.address > low ? e.address : low;
        uintptr_t to = e.address + e.bytes < high ? e.address + e.bytes : high;
        if (from < to) {
            keep_give_back(d, i, from, to, mapped);
            i = 0; /* the table changed order */
        } else {
            i++;
        }
    }
}

static void keep_evict_oldest(PwWineDmem *d)
{
    unsigned oldest = 0;
    for (unsigned i = 1; i < keep.count; i++)
        if (keep.e[i].since < keep.e[oldest].since) oldest = i;
    keep.stats.evictions++;
    keep_give_back(d, oldest, keep.e[oldest].address,
                   keep.e[oldest].address + keep.e[oldest].bytes, 1);
}

static void keep_expire(PwWineDmem *d)
{
    uint64_t now;
    unsigned i = 0;

    if (!keep.count) return;
    now = keep.now();
    while (i < keep.count) {
        if (now - keep.e[i].since > keep.max_age) {
            keep.stats.expiries++;
            keep_give_back(d, i, keep.e[i].address, keep.e[i].address + keep.e[i].bytes, 1);
            i = 0;
        } else {
            i++;
        }
    }
}

/* Commit [address, +bytes) from one kept entry that holds all of it, with
 * one run table entry free. 0 when done; nonzero with nothing changed. */
static int keep_take(PwWineDmem *d, uintptr_t address, size_t bytes, unsigned protection)
{
    const PwWineDmemOps *ops = &d->ops;
    unsigned i;
    KeepEntry e;
    int64_t offset;

    for (i = 0; i < keep.count; i++)
        if (keep.e[i].address <= address && address + bytes <= keep.e[i].address + keep.e[i].bytes) break;
    if (i == keep.count) return 1;
    e = keep.e[i];
    if (ops->protect(ops->context, address, bytes, READ_WRITE)) return 1;
#ifndef PW_DMEM_KEEP_RED_NO_ZERO
    memset((void *)address, 0, bytes);
#endif
    if (protection != READ_WRITE) {
        if (ops->protect(ops->context, address, bytes, protection)) {
            (void)ops->protect(ops->context, address, bytes, 0);
            return 1;
        }
        d->stats.protects++;
    }
    offset = e.offset + (int64_t)(address - e.address);
    /* Remove [address, +bytes) from the entry without giving it back. */
    if (address > e.address) {
        keep.e[i].bytes = address - e.address;
        if (address + bytes < e.address + e.bytes) {
            KeepEntry right = { address + bytes, e.address + e.bytes - (address + bytes),
                                e.offset + (int64_t)(address + bytes - e.address), e.since };
            if (keep.count < KEEP_SLOTS) keep.e[keep.count++] = right;
            else keep_return(d, right.address, right.bytes, right.offset, 1);
        }
    } else if (address + bytes < e.address + e.bytes) {
        keep.e[i] = (KeepEntry){ address + bytes, e.address + e.bytes - (address + bytes),
                                 e.offset + (int64_t)bytes, e.since };
    } else {
        keep_remove(i);
    }
    keep.total -= bytes;
    keep.stats.reuses++;
    keep.stats.reused_bytes += bytes;
    note_backed(d, address, bytes, 1);
    add_run(d, (PwWineDmemRun){ address, bytes, offset });
    return 0;
}

/* Back the reserved range [at, to) (no run touches it): kept parts are
 * taken back, the rest is backed fresh. One run entry per piece. */
static int keep_fill(PwWineDmem *d, uintptr_t at, uintptr_t to, unsigned protection)
{
    while (at < to) {
        uintptr_t piece = to, first = UINTPTR_MAX;
        unsigned k = KEEP_SLOTS;

        for (unsigned i = 0; i < keep.count; i++) {
            uintptr_t end = keep.e[i].address + keep.e[i].bytes;
            if (end > at && keep.e[i].address < to && keep.e[i].address < first) {
                first = keep.e[i].address;
                k = i;
            }
        }
        if (d->run_count + 1 > d->run_capacity) return -1;
        if (k != KEEP_SLOTS && first <= at) {
            uintptr_t end = keep.e[k].address + keep.e[k].bytes;
            piece = end < to ? end : to;
            if (keep_take(d, at, piece - at, protection)) {
                keep_cut(d, at, piece, 1);
                if (back(d, at, piece - at, protection)) return -1;
            }
        } else {
            if (k != KEEP_SLOTS) piece = first;
            if (back(d, at, piece - at, protection)) return -1;
        }
        at = piece;
    }
    return 0;
}

/* The run that holds all of [address, +bytes) with direct memory, or -1. */
static int64_t keep_run_of(const PwWineDmem *d, uintptr_t address, size_t bytes)
{
    uint32_t i = first_after(d, address);
    if (i < d->run_count && d->runs[i].address <= address &&
        address + bytes <= end_of(&d->runs[i]) && d->runs[i].offset != PW_WINE_DMEM_CALLER)
        return i;
    return -1;
}

int pw_wine_dmem_decommit(PwWineDmem *d, uintptr_t address, size_t bytes)
{
    int64_t r;

    if (!keep_on(d)) return pw_wine_dmem_replace(d, address, bytes, 0);
    lock(d);
    keep_expire(d);
    if (valid(d, address, bytes) && bytes >= KEEP_MIN && bytes <= keep.cap &&
        d->run_count + 1 <= d->run_capacity && (r = keep_run_of(d, address, bytes)) >= 0) {
        PwWineDmemRun run = d->runs[r];
        int64_t offset = run.offset + (int64_t)(address - run.address);
        uintptr_t end = address + bytes;

        while (keep.count && (keep.total + bytes > keep.cap || keep.count == KEEP_SLOTS))
            keep_evict_oldest(d);
        /* Eviction never touches runs, so r still names the run. */
        if (!d->ops.protect(d->ops.context, address, bytes, 0)) {
            d->stats.protects++;
            /* Drop the run's share without releasing it (forget() minus
             * release; the run is cut in two at most once). */
            if (address > run.address) d->runs[r].bytes = address - run.address;
            if (end < end_of(&run)) {
                PwWineDmemRun right = { end, end_of(&run) - end, run.offset + (int64_t)(end - run.address) };
                if (address > run.address) insert_at(d, (uint32_t)r + 1, right); else d->runs[r] = right;
            } else if (address == run.address) {
                remove_at(d, (uint32_t)r);
            }
            note_backed(d, address, bytes, -1);
            keep.e[keep.count++] = (KeepEntry){ address, bytes, offset, keep.now() };
            keep.total += bytes;
            keep.stats.kept++;
            keep.stats.kept_bytes += bytes;
            if (keep.total > keep.stats.peak_total) keep.stats.peak_total = keep.total;
            unlock(d);
            return 0;
        }
        d->stats.failures++;
    }
    unlock(d);
    return pw_wine_dmem_replace(d, address, bytes, 0);
}

void pw_wine_dmem_keep_config(PwWineDmem *d, size_t cap_bytes, uint64_t max_age, uint64_t (*now)(void))
{
    lock(d);
    if (keep.owner == d && keep.count) keep_cut(d, 0, UINTPTR_MAX, 1);
    memset(&keep, 0, sizeof(keep));
    if (cap_bytes && now) {
        keep.owner = d;
        keep.cap = cap_bytes;
        keep.max_age = max_age;
        keep.now = now;
    }
    unlock(d);
}

void pw_wine_dmem_keep_stats(PwWineDmem *d, PwWineDmemKeepStats *stats)
{
    lock(d);
    *stats = keep.stats;
    stats->total = keep_on(d) ? keep.total : 0;
    stats->entries = keep_on(d) ? keep.count : 0;
    unlock(d);
}
