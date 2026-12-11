/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* Host helpers. See jk_host.h. */
#include "jk_host.h"
#include "jk_fs.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define STATFS_VERSION 0x20030518u         /* FreeBSD 5..11: 472 bytes */
#define STATFS_VERSION_INO64 0x20140518u   /* FreeBSD 12+: 2344 bytes, same head */

long long jk_host_statfs_free(const void *buf, size_t len)
{
    struct { uint32_t version, type; uint64_t flags, bsize, iosize, blocks, bfree; int64_t bavail; } h;
    if (!buf || len < sizeof h) return -1;
    memcpy(&h, buf, sizeof h);
    if ((h.version != STATFS_VERSION && h.version != STATFS_VERSION_INO64) || h.bsize < 512 || h.bsize > (1u << 20) || h.bavail < 0
        || (uint64_t)h.bavail > (uint64_t)INT64_MAX / h.bsize)
        return -1;
    return (long long)h.bavail * (long long)h.bsize;
}

/* One call of the chain: -1 unknown, else the free bytes. Logs the first
 * failure (and the first success after it) once per probe. */
static long long free_try(JkFreeProbe *p, JkStatfsFn fn, const char *kind, const char *path)
{
    /* 4 KiB: room for the 472-byte FreeBSD 9 struct and the 2344-byte ino64 one. */
    static union { uint8_t raw[4096]; uint64_t align; } st;
    int err = 0, rc;
    long long got;
    char line[400];

    if (!fn) return -1;
    memset(&st, 0, sizeof st);
    rc = fn(p->ctx, path, &st, sizeof st, &err);
    got = rc >= 0 ? jk_host_statfs_free(&st, sizeof st) : -1;
    if (got < 0 && p->logged == 0) {
        int n = snprintf(line, sizeof line, "free space probe: call=%s rc=%d errno=%d raw=", kind, rc, err);
        for (int i = 0; i < 64 && n > 0 && n + 3 < (int)sizeof line; i++, n += 2)
            snprintf(line + n, sizeof line - (size_t)n, "%02x", st.raw[i]);
        if (n > 0 && n < (int)sizeof line) snprintf(line + n, sizeof line - (size_t)n, " path=%s", path);
        p->logged = 1;
        if (p->log) p->log(p->ctx, line);
    } else if (got >= 0 && p->logged == 1) {
        snprintf(line, sizeof line, "free space probe: ok call=%s path=%s", kind, path);
        p->logged = 2;
        if (p->log) p->log(p->ctx, line);
    }
    return got;
}

long long jk_host_free_probe(JkFreeProbe *p, const char *path)
{
    char parent[512];
    long long got;
    size_t n;

    if (!p || !path || !*path) return -1;
    if ((got = free_try(p, p->fstatfs_dir, "fstatfs", path)) >= 0) return got;
    if ((got = free_try(p, p->statfs_path, "statfs", path)) >= 0) return got;
    /* The parent folder (the path may not exist yet), never "/". */
    n = strlen(path);
    if (n >= sizeof parent) return -1;
    memcpy(parent, path, n + 1);
    while (n > 1 && parent[n - 1] == '/') parent[--n] = 0;
    while (n > 0 && parent[n - 1] != '/') n--;
    while (n > 1 && parent[n - 1] == '/') n--;
    if (n <= 1) return -1;
    parent[n] = 0;
    if ((got = free_try(p, p->fstatfs_dir, "fstatfs-parent", parent)) >= 0) return got;
    return free_try(p, p->statfs_path, "statfs-parent", parent);
}

int jk_host_stamp(long long t, char *out, size_t cap)
{
    if (t < 0 || !out || cap < 16) return -1;
    long long days = t / 86400, rem = t % 86400;
    /* civil from days (H. Hinnant), days since 1970-01-01 */
    long long z = days + 719468, era = z / 146097;
    long long doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long y = yoe + era * 400, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1;
    long long m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) y++;
    snprintf(out, cap, "%04lld-%02lld-%02lld_%02lld%02lld", y, m, d, rem / 3600, rem % 3600 / 60);
    return 0;
}

const char *jk_host_first_dir(const char *const *paths)
{
    for (; paths && *paths; paths++)
        if (jk_fs_is_dir(*paths)) return *paths;
    return NULL;
}

