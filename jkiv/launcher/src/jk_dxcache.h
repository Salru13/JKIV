/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright 2026 XxXJoker13XxX and contributors
 *
 * DXVK state cache files (version 10): the union of the shipped cache and the player's own. */
#ifndef JK_DXCACHE_H
#define JK_DXCACHE_H
#include <stddef.h>

/* Whole entries at the start of d (0: not a version 10 file). *used = bytes up to the end of the last whole entry. */
int jk_dxcache_scan(const unsigned char *d, size_t n, size_t *used);

/* Union: every shipped entry, then the player's entries that are not among them (the server stops reading at the
 * first bad entry, so the known good ones come first). Returns a malloc'd file and its size in *out_n, *added = the
 * number of shipped entries the player did not have. NULL: ship is not a version 10 file, or out of memory. */
unsigned char *jk_dxcache_union(const unsigned char *ship, size_t ship_n, const unsigned char *own, size_t own_n,
                                size_t *out_n, int *added);
#endif
