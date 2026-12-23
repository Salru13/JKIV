/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright 2026 XxXJoker13XxX and contributors
 *
 * File: "DXVK", u32 version, u32 0, then entries: u32 (stage mask 8 bits, data size 24 bits), SHA-1 of the data (20
 * bytes), data. Two entries are the same when these 24 bytes are the same. */
#include "jk_dxcache.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { HEAD = 12, ENTRY = 24, MAX_DATA = 1024 }; /* MAX_DATA: the server refuses a bigger entry */

static uint32_t rd32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* size of the whole entry at p with n bytes left, 0: torn or not an entry */
static size_t entry_size(const unsigned char *p, size_t n)
{
    if (n < ENTRY) return 0;
    size_t data = rd32(p) >> 8;
    return data && data <= MAX_DATA && n - ENTRY >= data ? ENTRY + data : 0;
}

int jk_dxcache_scan(const unsigned char *d, size_t n, size_t *used)
{
    if (used) *used = 0;
    if (!d || n < HEAD || memcmp(d, "DXVK", 4) || rd32(d + 4) != 10) return 0;
    size_t at = HEAD, e;
    int count = 0;
    while ((e = entry_size(d + at, n - at)) != 0) { at += e; count++; }
    if (used) *used = at;
    return count;
}

/* open addressing over the first hash bytes; slots hold an offset into d (0: free, an entry never starts at 0) */
static int find_or_put(const unsigned char **slot, size_t mask, const unsigned char *e, int put)
{
    size_t i = rd32(e + 4) & mask;
    while (slot[i]) {
        if (!memcmp(slot[i], e, ENTRY)) return 1;
        i = (i + 1) & mask;
    }
    if (put) slot[i] = e;
    return 0;
}

unsigned char *jk_dxcache_union(const unsigned char *ship, size_t ship_n, const unsigned char *own, size_t own_n,
                                size_t *out_n, int *added)
{
    size_t su, ou;
    int sc = jk_dxcache_scan(ship, ship_n, &su), oc = jk_dxcache_scan(own, own_n, &ou), both = 0;
    if (!sc) return NULL;
    size_t cap = 64;
    while (cap < 2 * ((size_t)sc + (size_t)oc)) cap *= 2;
    const unsigned char **slot = calloc(cap, sizeof *slot);
    unsigned char *out = malloc(su + (oc ? ou - HEAD : 0));
    if (!slot || !out) { free(slot); free(out); return NULL; }
    memcpy(out, ship, su);
    size_t n = su;
    for (size_t at = HEAD; at < su; at += entry_size(ship + at, su - at)) find_or_put(slot, cap - 1, ship + at, 1);
    if (oc)
        for (size_t at = HEAD, e; at < ou; at += e) {
            e = entry_size(own + at, ou - at);
            if (find_or_put(slot, cap - 1, own + at, 1)) { both++; continue; }
            memcpy(out + n, own + at, e);
            n += e;
        }
    free(slot);
    *out_n = n;
    *added = sc - both;
    return out;
}
