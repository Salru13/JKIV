/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright 2026 XxXJoker13XxX and contributors */
#include "jk_dxcache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

static size_t put(unsigned char *b, size_t at, unsigned id, unsigned data)
{
    unsigned w = 17u | data << 8;
    memcpy(b + at, &w, 4);
    memset(b + at + 4, 0, 20);
    memcpy(b + at + 4, &id, sizeof id);
    memset(b + at + 24, (int)id, data);
    return at + 24 + data;
}

static size_t head(unsigned char *b, unsigned version)
{
    unsigned z = 0;
    memcpy(b, "DXVK", 4); memcpy(b + 4, &version, 4); memcpy(b + 8, &z, 4);
    return 12;
}

int main(int argc, char **argv)
{
    static unsigned char s[4096], o[4096];
    size_t sn = head(s, 10), on = head(o, 10), n = 0, used = 0;
    for (unsigned i = 1; i <= 5; i++) sn = put(s, sn, i, 100 + i);
    /* the player: two shipped ones, two of his own (id 65 collides with id 1 in the table) */
    on = put(o, on, 2, 102); on = put(o, on, 65, 50); on = put(o, on, 5, 105); on = put(o, on, 99, 60);
    int added = -1;
    CHECK(jk_dxcache_scan(s, sn, &used) == 5 && used == sn);
    unsigned char *u = jk_dxcache_union(s, sn, o, on, &n, &added);
    CHECK(u && added == 3);
    CHECK(u && jk_dxcache_scan(u, n, &used) == 7 && used == n);
    CHECK(u && !memcmp(u, s, sn));                       /* shipped entries first, untouched */
    CHECK(n == sn + 24 + 50 + 24 + 60);
    /* again: nothing to add */
    size_t n2 = 0;
    unsigned char *u2 = jk_dxcache_union(s, sn, u, n, &n2, &added);
    CHECK(u2 && added == 0 && n2 == n && !memcmp(u, u2, n));
    free(u2); free(u);
    /* a torn tail (console switched off while writing): the whole entries are kept */
    u = jk_dxcache_union(s, sn, o, on - 7, &n, &added);
    CHECK(u && added == 3 && n == sn + 24 + 50);
    free(u);
    /* no player file, an empty one, another version, garbage: the shipped file */
    u = jk_dxcache_union(s, sn, NULL, 0, &n, &added);
    CHECK(u && added == 5 && n == sn && !memcmp(u, s, n)); free(u);
    u = jk_dxcache_union(s, sn, o, 12, &n, &added);
    CHECK(u && added == 5 && n == sn); free(u);
    o[4] = 9;
    u = jk_dxcache_union(s, sn, o, on, &n, &added);
    CHECK(u && added == 5 && n == sn); free(u);
    CHECK(!jk_dxcache_union(o, on, s, sn, &n, &added));  /* a bad shipped file is never used */
    CHECK(!jk_dxcache_union((const unsigned char *)"x", 1, s, sn, &n, &added));
    /* an oversized entry ends the file */
    size_t bn = head(s, 10); bn = put(s, bn, 1, 1025);
    CHECK(jk_dxcache_scan(s, bn, &used) == 0 && used == 12);
    /* optional: two real files */
    if (argc == 3) {
        unsigned char *f[2]; size_t fn[2];
        for (int i = 0; i < 2; i++) {
            FILE *p = fopen(argv[i + 1], "rb");
            if (!p) return 1;
            fseek(p, 0, SEEK_END); fn[i] = (size_t)ftell(p); rewind(p);
            f[i] = malloc(fn[i]);
            CHECK(fread(f[i], 1, fn[i], p) == fn[i]); fclose(p);
        }
        u = jk_dxcache_union(f[0], fn[0], f[1], fn[1], &n, &added);
        printf("real files: %d + %d entries -> %d, shipped ones added %d\n", jk_dxcache_scan(f[0], fn[0], NULL),
               jk_dxcache_scan(f[1], fn[1], NULL), u ? jk_dxcache_scan(u, n, NULL) : 0, added);
        free(u); free(f[0]); free(f[1]);
    }
    printf("test_jk_dxcache: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
