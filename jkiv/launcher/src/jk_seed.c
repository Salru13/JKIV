/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* The Wine prefix seed. See jk_seed.h. */
#include "jk_seed.h"
#include "jk_fs.h"
#include "jk_sha256.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define INDEX_MAX (4u * 1024u * 1024u)
#define MARGIN (16LL << 20)               /* room left over after the copy */

typedef struct Entry {
    char kind;                            /* 'd', 'l', 'f' */
    const char *rel, *target, *sha, *src; /* src: "obj" or "app:<path>" */
    long long size;
} Entry;

typedef struct Index {
    char *text;                           /* the parsed copy: entries point into it */
    Entry *e;
    int n;
    char sha[65];
} Index;

static void say(char *why, size_t cap, const char *fmt, const char *a)
{
    if (why && cap) snprintf(why, cap, fmt, a ? a : "");
}

static int is_hex64(const char *s)
{
    if (!s || strlen(s) != 64) return 0;
    for (const char *p = s; *p; p++)
        if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f'))) return 0;
    return 1;
}

/* Relative, inside the prefix: no leading '/', no '.' or '..' segment, no
 * backslash, no control byte. */
static int safe_rel(const char *p)
{
    if (!p || !*p || *p == '/' || strlen(p) >= 512) return 0;
    for (const char *s = p; *s; s++)
        if ((unsigned char)*s < 0x20 || *s == '\\') return 0;
    const char *seg = p;
    for (;;) {
        const char *end = strchr(seg, '/');
        size_t n = end ? (size_t)(end - seg) : strlen(seg);
        if (n == 0 || (n == 1 && seg[0] == '.') || (n == 2 && seg[0] == '.' && seg[1] == '.')) return 0;
        if (!end) return 1;
        seg = end + 1;
    }
}

static void index_free(Index *ix)
{
    free(ix->text);
    free(ix->e);
    memset(ix, 0, sizeof *ix);
}

/* Last space in s (for "<relpath with spaces> <source>"). */
static char *last_space(char *s)
{
    char *r = NULL;
    for (; *s; s++)
        if (*s == ' ') r = s;
    return r;
}

static int index_load(const char *seed_dir, Index *ix, char *why, size_t cap)
{
    char path[1024];
    size_t len = 0;
    memset(ix, 0, sizeof *ix);
    if (!seed_dir || jk_fs_join(path, sizeof path, seed_dir, JK_SEED_INDEX) < 0) { say(why, cap, "no seed in the package", NULL); return -1; }
    ix->text = jk_fs_read(path, INDEX_MAX, &len);
    if (!ix->text) { say(why, cap, "the package has no prefix seed", NULL); return -1; }
    jk_sha256_hex(ix->text, len, ix->sha);
    int lines = 0;
    for (size_t i = 0; i < len; i++) lines += ix->text[i] == '\n';
    ix->e = calloc((size_t)lines + 1, sizeof *ix->e);
    if (!ix->e) { say(why, cap, "out of memory", NULL); index_free(ix); return -1; }
    char *line = ix->text, *next;
    int first = 1, ln = 0;
    for (; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        ln++;
        size_t l = strlen(line);
        if (l && line[l - 1] == '\r') line[--l] = 0;
        if (first) {
            if (strcmp(line, "JKSEED 1")) { say(why, cap, "the prefix seed index has an unknown format", NULL); index_free(ix); return -1; }
            first = 0;
            continue;
        }
        if (!l) continue;
        Entry *e = &ix->e[ix->n];
        char *rest = line + 2;
        int ok = l > 2 && line[1] == ' ';
        e->kind = line[0];
        if (ok && e->kind == 'd') {
            e->rel = rest;
        } else if (ok && e->kind == 'l') {
            char *sp = strchr(rest, ' ');
            ok = sp != NULL && sp != rest;
            if (ok) { *sp = 0; e->target = rest; e->rel = sp + 1; }
        } else if (ok && e->kind == 'f') {
            char *sp1 = strchr(rest, ' '), *sp2 = sp1 ? strchr(sp1 + 1, ' ') : NULL, *last = sp2 ? last_space(sp2 + 1) : NULL;
            ok = last != NULL;
            if (ok) {
                *sp1 = *sp2 = *last = 0;
                e->sha = rest;
                char *end = NULL;
                errno = 0;
                e->size = strtoll(sp1 + 1, &end, 10);
                e->rel = sp2 + 1;
                e->src = last + 1;
                ok = is_hex64(e->sha) && end && !*end && errno == 0 && e->size >= 0 &&
                     (!strcmp(e->src, "obj") || (!strncmp(e->src, "app:", 4) && safe_rel(e->src + 4)));
            }
        } else {
            ok = 0;
        }
        if (!ok || !safe_rel(e->rel)) {
            char n[16];
            snprintf(n, sizeof n, "%d", ln);
            say(why, cap, "the prefix seed index is damaged (line %s)", n);
            index_free(ix);
            return -1;
        }
        ix->n++;
    }
    if (first) { say(why, cap, "the prefix seed index is empty", NULL); index_free(ix); return -1; }
    return 0;
}

/* 1 when dir/.jkseed-complete is exactly "<sha>\n". */
static int marker_matches(const char *dir, const char *sha)
{
    char path[1024];
    size_t len = 0;
    if (jk_fs_join(path, sizeof path, dir, JK_SEED_MARKER) < 0) return 0;
    char *t = jk_fs_read(path, 256, &len);
    int ok = t && len == 65 && !memcmp(t, sha, 64) && t[64] == '\n';
    free(t);
    return ok;
}

/* 1 when dir/.jkseed-complete is a marker of ours ("<64 hex>\n"), any index;
 * its sha goes to out. */
static int own_marker(const char *dir, char out[65])
{
    char path[1024];
    size_t len = 0;
    if (jk_fs_join(path, sizeof path, dir, JK_SEED_MARKER) < 0) return 0;
    char *t = jk_fs_read(path, 256, &len);
    int ok = t && len == 65 && t[64] == '\n';
    if (ok) {
        t[64] = 0;
        ok = is_hex64(t);
        if (ok) memcpy(out, t, 65);
    }
    free(t);
    return ok;
}

int jk_seed_state(const char *seed_dir, const char *prefix_dir)
{
    char path[1024];
    if (!seed_dir || jk_fs_join(path, sizeof path, seed_dir, JK_SEED_INDEX) < 0 || !jk_fs_exists(path)) return -1;
    size_t len = 0;
    char *t = jk_fs_read(path, INDEX_MAX, &len), sha[65];
    if (!t) return 0;
    jk_sha256_hex(t, len, sha);
    free(t);
    return prefix_dir && jk_fs_is_dir(prefix_dir) && marker_matches(prefix_dir, sha) ? 1 : 0;
}

/* The file's source: seed/objects/<sha> or the first app root that has it. */
static int source_of(const Entry *e, const char *seed_dir, const char *const *roots, int nroots, char *out, size_t cap)
{
    char rel[100];
    if (!strcmp(e->src, "obj")) {
        snprintf(rel, sizeof rel, "objects/%s", e->sha);
        return jk_fs_join(out, cap, seed_dir, rel);
    }
    for (int i = 0; i < nroots; i++) {
        if (!roots || !roots[i]) continue;
        if (jk_fs_join(out, cap, roots[i], e->src + 4) == 0 && jk_fs_exists(out)) return 0;
    }
    return -1;
}

/* 1 when path is a regular file of the size and hash pinned. */
static int file_matches(const char *path, const Entry *e)
{
    struct stat st;
    char got[65];
    if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode) || (long long)st.st_size != e->size) return 0;
    return jk_fs_sha256(path, got, NULL) == 0 && !strcmp(got, e->sha);
}

static int no_link_inside(const char *root, const char *rel);

static int make_link(const char *root, const Entry *e)
{
    char path[1024], have[512], parent[512];
    if (jk_fs_join(path, sizeof path, root, e->rel) < 0) return -1;
    snprintf(parent, sizeof parent, "%s", e->rel);
    char *slash = strrchr(parent, '/');
    if (slash && (*slash = 0, no_link_inside(root, parent) < 0)) return -1;   /* never through another link */
    ssize_t n = readlink(path, have, sizeof have - 1);
    if (n >= 0) {
        have[n] = 0;
        if (!strcmp(have, e->target)) return 0;
    }
    struct stat st;
    if (lstat(path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) return -1;          /* a folder where the link goes: refused, never emptied */
        if (unlink(path) != 0) return -1;
    }
    if (jk_fs_mkdir_parent(path) < 0) return -1;
    return symlink(e->target, path);
}

/* 0 when no existing component of root/rel is a link and every existing
 * component but the last is a folder (the last may be anything: the caller
 * decides). Keeps a write from leaving the prefix through z: -> /. */
static int no_link_inside(const char *root, const char *rel)
{
    char path[1024];
    if (jk_fs_join(path, sizeof path, root, rel) < 0) return -1;
    size_t base = strlen(root);
    for (char *s = path + base + 1;; s++) {
        if (*s != '/' && *s) continue;
        char keep = *s;
        *s = 0;
        struct stat st;
        int r = lstat(path, &st);
        *s = keep;
        if (r != 0) return errno == ENOENT ? 0 : -1;
        if (S_ISLNK(st.st_mode)) return -1;
        if (!keep) return 0;
        if (!S_ISDIR(st.st_mode)) return -1;
    }
}

static void parent_of(const char *path, char *out, size_t cap)
{
    snprintf(out, cap, "%s", path);
    char *s = strrchr(out, '/');
    if (s && s != out) *s = 0;
}

/* ---- saves across a reseed (r11) ---------------------------------------------------------------
 * GTA IV and VC keep saves and settings in Local AppData\Rockstar Games (and Roaming\Rockstar Games) of the
 * prefix's user. A new seed moves the old prefix aside; these folders are copied (files only, never through a
 * link, never over a file the new seed has) into the new prefix's user before it goes into place. */
static const char *const CARRY[] = { "AppData/Local/Rockstar Games", "AppData/Roaming/Rockstar Games" };

static int copy_tree_missing(const char *from, const char *to, int depth)
{
    if (depth > 12) return 0;
    DIR *dp = opendir(from);
    if (!dp) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (e->d_name[0] == '.' && (!e->d_name[1] || (e->d_name[1] == '.' && !e->d_name[2]))) continue;
        char src[1024], dst[1024];
        if (jk_fs_join(src, sizeof src, from, e->d_name) < 0 || jk_fs_join(dst, sizeof dst, to, e->d_name) < 0) continue;
        struct stat st;
        if (lstat(src, &st) != 0 || S_ISLNK(st.st_mode)) continue;
        if (S_ISDIR(st.st_mode)) { int k = copy_tree_missing(src, dst, depth + 1); if (k < 0) { closedir(dp); return -1; } n += k; continue; }
        if (!S_ISREG(st.st_mode) || jk_fs_exists(dst)) continue;
        if (jk_fs_mkdir_parent(dst) < 0 || jk_fs_copy_checked(src, dst, NULL) < 0) { closedir(dp); return -1; }
        n++;
    }
    closedir(dp);
    return n;
}

/* the one user folder of a prefix (not Public); 0 found */
static int user_of(const char *prefix, char *out, size_t cap)
{
    char users[1024];
    if (jk_fs_join(users, sizeof users, prefix, "drive_c/users") < 0) return -1;
    DIR *dp = opendir(users);
    if (!dp) return -1;
    int found = 0;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "Public")) continue;
        char p[1100];
        if (jk_fs_join(p, sizeof p, users, e->d_name) < 0 || !jk_fs_is_dir(p)) continue;
        if (!found) snprintf(out, cap, "%s", e->d_name);
        found++;
    }
    closedir(dp);
    return found == 1 ? 0 : -1;
}

/* the newest <prefix>.old-* folder (a resumed import after the move aside) */
static int newest_aside(const char *prefix_dir, char *out, size_t cap)
{
    char parent[1024];
    parent_of(prefix_dir, parent, sizeof parent);
    const char *base = strrchr(prefix_dir, '/');
    base = base ? base + 1 : prefix_dir;
    char stem[300];
    snprintf(stem, sizeof stem, "%s.old-", base);
    DIR *dp = opendir(parent);
    if (!dp) return -1;
    time_t best = 0;
    int ok = -1;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (strncmp(e->d_name, stem, strlen(stem))) continue;
        char p[1100];
        struct stat st;
        if (jk_fs_join(p, sizeof p, parent, e->d_name) < 0 || stat(p, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        if (ok < 0 || st.st_mtime >= best) { best = st.st_mtime; snprintf(out, cap, "%s", p); ok = 0; }
    }
    closedir(dp);
    return ok;
}

/* copies the old prefix's Rockstar Games folders into staging; returns files copied, -1 on a copy error */
static int carry_saves(const char *old_prefix, const char *staging)
{
    char users[1024], to_user[256] = "";
    if (jk_fs_join(users, sizeof users, old_prefix, "drive_c/users") < 0) return 0;
    if (user_of(staging, to_user, sizeof to_user) < 0) to_user[0] = 0;
    DIR *dp = opendir(users);
    if (!dp) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "Public")) continue;
        for (size_t i = 0; i < sizeof CARRY / sizeof CARRY[0]; i++) {
            char from[1400], to[1400];
            snprintf(from, sizeof from, "%s/%s/%s", users, e->d_name, CARRY[i]);
            if (!jk_fs_is_dir(from)) continue;
            snprintf(to, sizeof to, "%s/drive_c/users/%s/%s", staging, to_user[0] ? to_user : e->d_name, CARRY[i]);
            int k = copy_tree_missing(from, to, 0);
            if (k < 0) { closedir(dp); return -1; }
            n += k;
        }
    }
    closedir(dp);
    return n;
}

int jk_seed_import(const char *seed_dir, const char *const *app_roots, int nroots, const char *prefix_dir,
                   JkProgress cb, void *ctx, char *why, size_t cap)
{
    char dummy[8], staging[1024], path[1024], src[1024], part[1100];
    if (!why || !cap) { why = dummy; cap = sizeof dummy; }
    why[0] = 0;
    if (!seed_dir || !prefix_dir || prefix_dir[0] != '/' || nroots < 0) { say(why, cap, "bad arguments", NULL); return -1; }
    Index ix;
    if (index_load(seed_dir, &ix, why, cap) < 0) return -1;
    int rc = -1;
    char carry_from[1100] = "";

    /* 1. Our marker: present. A prefix without it is someone else's, except
     *    an empty folder (jk_layout_make makes System/prefix): rmdir only
     *    succeeds on an empty one. */
    if (jk_fs_exists(prefix_dir)) {
        if (jk_fs_is_dir(prefix_dir) && marker_matches(prefix_dir, ix.sha)) { rc = 1; goto done; }
        if (jk_fs_is_dir(prefix_dir) && rmdir(prefix_dir) == 0) goto fresh;
        /* An older seed of ours (a well-formed marker of another index): moved
         * aside to <prefix>.old-<8 hex>[.N], never deleted (lead ruling), then a
         * fresh import that copies the saves over (step 3b). */
        char old[65];
        if (jk_fs_is_dir(prefix_dir) && own_marker(prefix_dir, old)) {
            char aside[1100];
            int k;
            for (k = 1; k < 100; k++) {
                if (k == 1) snprintf(aside, sizeof aside, "%s.old-%.8s", prefix_dir, old);
                else snprintf(aside, sizeof aside, "%s.old-%.8s.%d", prefix_dir, old, k);
                if (!jk_fs_exists(aside)) break;
            }
            if (k == 100 || jk_fs_rename(prefix_dir, aside) < 0) {
                say(why, cap, "could not move the older Wine prefix aside; it was left untouched", NULL);
                goto done;
            }
            const char *base = strrchr(aside, '/');
            say(why, cap, "the older Wine prefix was moved aside to %s", base ? base + 1 : aside);
            snprintf(carry_from, sizeof carry_from, "%s", aside);
            goto fresh;
        }
        say(why, cap, "a Wine prefix folder is already there and was not made by this package; it was left untouched", NULL);
        rc = -2;
        goto done;
    }

fresh:
    /* 2. Room for what is still to copy (stat only; unknown free space goes on). */
    if (snprintf(staging, sizeof staging, "%s.staging", prefix_dir) >= (int)sizeof staging) { say(why, cap, "path too long", NULL); goto done; }
    if (jk_fs_exists(staging) && !jk_fs_is_dir(staging)) { say(why, cap, "the prefix staging entry is not a folder", NULL); rc = -2; goto done; }
    {
        long long need = 0;
        for (int i = 0; i < ix.n; i++) {
            if (ix.e[i].kind != 'f') continue;
            if (jk_fs_join(path, sizeof path, staging, ix.e[i].rel) < 0) continue;
            if (jk_fs_size(path) != ix.e[i].size) need += ix.e[i].size;
        }
        char parent[1024];
        parent_of(prefix_dir, parent, sizeof parent);
        long long free_b = jk_fs_free_bytes(parent);
        if (free_b >= 0 && need > 0 && free_b < need + MARGIN) {
            char n[96];
            snprintf(n, sizeof n, "%lld MB, %lld MB free", (need + MARGIN + (1 << 20) - 1) >> 20, free_b >> 20);
            say(why, cap, "not enough space for the Wine prefix: it needs %s", n);
            goto done;
        }
    }

    /* 3. Build in staging: folders, links, then every file checked. */
    if (jk_fs_mkdir_p(staging) < 0) { say(why, cap, "could not make the prefix staging folder", NULL); goto done; }
    int files = 0, done_n = 0;
    for (int i = 0; i < ix.n; i++) files += ix.e[i].kind == 'f';
    for (int i = 0; i < ix.n; i++) {
        const Entry *e = &ix.e[i];
        if (e->kind != 'd') continue;
        if (no_link_inside(staging, e->rel) == 0 && jk_fs_join(path, sizeof path, staging, e->rel) == 0 &&
            (jk_fs_is_dir(path) || jk_fs_mkdir_p(path) == 0))
            continue;
        say(why, cap, "could not make the prefix folder %s", e->rel);
        goto done;
    }
    for (int i = 0; i < ix.n; i++) {
        const Entry *e = &ix.e[i];
        if (e->kind != 'l') continue;
        if (make_link(staging, e) < 0) { say(why, cap, "could not make the prefix link %s", e->rel); goto done; }
    }
    for (int i = 0; i < ix.n; i++) {
        const Entry *e = &ix.e[i];
        if (e->kind != 'f') continue;
        if (cb) cb(ctx, done_n, files, e->rel);
        if (no_link_inside(staging, e->rel) < 0 || jk_fs_join(path, sizeof path, staging, e->rel) < 0) {
            say(why, cap, "the prefix seed names a file through a link: %s", e->rel);
            goto done;
        }
        if (!file_matches(path, e)) {
            if (source_of(e, seed_dir, app_roots, nroots, src, sizeof src) < 0 || !jk_fs_exists(src)) {
                say(why, cap, "the package is missing a prefix file (%s); reinstall JKIV", e->rel);
                goto done;
            }
            snprintf(part, sizeof part, "%s.jkseed-part", path);
            if (jk_fs_copy_checked(src, part, e->sha) < 0) {
                (void)unlink(part);
                say(why, cap, "a prefix file in the package is damaged or could not be copied (%s)", e->rel);
                goto done;
            }
            if (jk_fs_rename(part, path) < 0) { (void)unlink(part); say(why, cap, "could not place the prefix file %s", e->rel); goto done; }
        }
        done_n++;
    }
    if (cb) cb(ctx, files, files, "");

    /* 3b. Saves and settings of the older prefix (moved aside now, or by an import that was cut) */
    if (!carry_from[0]) (void)newest_aside(prefix_dir, carry_from, sizeof carry_from);
    if (carry_from[0]) {
        int k = carry_saves(carry_from, staging);
        if (k < 0) { say(why, cap, "could not copy your saves from the older Wine prefix; they are still in it", NULL); goto done; }
        if (k > 0) {
            size_t l = strlen(why);
            snprintf(why + l, cap - l, "%syour saves and settings were copied over (%d files)", l ? "; " : "", k);
        }
    }

    /* 4. Every file checked: the marker last, then the rename into place. */
    {
        char text[66];
        snprintf(text, sizeof text, "%s\n", ix.sha);
        if (jk_fs_join(path, sizeof path, staging, JK_SEED_MARKER) < 0 || jk_fs_write_atomic(path, text, 65) < 0) {
            say(why, cap, "could not write the prefix marker", NULL);
            goto done;
        }
    }
    if (jk_fs_rename(staging, prefix_dir) < 0) { say(why, cap, "could not move the finished prefix into place", NULL); goto done; }
    rc = 0;
done:
    index_free(&ix);
    return rc;
}

/* ---- damaged registry files (r21) --------------------------------------------------------------- */

static const Entry *entry_of(const Index *ix, const char *rel)
{
    for (int i = 0; i < ix->n; i++)
        if (ix->e[i].kind == 'f' && !strcmp(ix->e[i].rel, rel)) return &ix->e[i];
    return NULL;
}

/* A last line without its newline: 1 when it is still a whole one (a file edited by hand), 0 when it is cut. */
static int whole_line(const char *l, size_t n)
{
    if (n && l[n - 1] == '\r') n--;
    size_t v = 0;
    for (size_t i = 0; i + 1 < n && !v; i++)
        if (l[i + 1] == '=' && ((l[i] == '"' && i) || (l[i] == '@' && !i))) v = i + 2;
    if (!v || v >= n) return 0;
    if (n - v == 14 && !memcmp(l + v, "dword:", 6)) return strspn(l + v + 6, "0123456789abcdefABCDEF") >= 8;
    if (!memchr(l + v, '"', n - v - 1) || l[n - 1] != '"') return 0;
    size_t b = 0;
    while (n - 2 - b > v && l[n - 2 - b] == '\\') b++;
    return b % 2 == 0;
}

int jk_seed_reg_state(const char *seed_dir, const char *prefix_dir, const char *rel)
{
    static const char HEAD[] = "WINE REGISTRY Version ";
    char path[1024], why[200];
    struct stat st;
    Index ix;
    if (!prefix_dir || jk_fs_join(path, sizeof path, prefix_dir, rel) < 0) return -1;
    if (index_load(seed_dir, &ix, why, sizeof why) < 0) return -1;
    const Entry *e = entry_of(&ix, rel);
    long long want = e ? e->size : -1;
    index_free(&ix);
    if (want < 0) return 1;
    if (lstat(path, &st) != 0) return errno == ENOENT ? 0 : -1;
    if (!S_ISREG(st.st_mode)) return -1;
    if (st.st_size == 0 || st.st_size < want / 2) return 0;
    size_t len = 0;
    char *d = jk_fs_read(path, 64u << 20, &len);
    if (!d) return -1;
    int ok = len >= sizeof HEAD - 1 && !memcmp(d, HEAD, sizeof HEAD - 1) && !memchr(d, 0, len);
    if (ok && d[len - 1] != '\n') {
        size_t s = len;
        while (s && d[s - 1] != '\n') s--;
        ok = whole_line(d + s, len - s);
    }
    free(d);
    return ok;
}

int jk_seed_restore(const char *seed_dir, const char *const *app_roots, int nroots, const char *prefix_dir,
                    const char *rel, const char *kept, char *why, size_t cap)
{
    char path[1024], src[1024], part[1100];
    struct stat st;
    Index ix;
    if (!prefix_dir || !kept || jk_fs_join(path, sizeof path, prefix_dir, rel) < 0) { say(why, cap, "bad arguments", NULL); return -1; }
    if (index_load(seed_dir, &ix, why, cap) < 0) return -1;
    const Entry *e = entry_of(&ix, rel);
    int rc = -1;
    snprintf(part, sizeof part, "%s.jkseed-part", path);
    if (!e || no_link_inside(prefix_dir, rel) < 0) say(why, cap, "%s is not a file of the prefix seed", rel);
    else if (source_of(e, seed_dir, app_roots, nroots, src, sizeof src) < 0 || !jk_fs_exists(src)) say(why, cap, "the package is missing %s; reinstall JKIV", rel);
    else if (jk_fs_copy_checked(src, part, e->sha) < 0) say(why, cap, "%s could not be written (disk full?)", rel);
    else if (lstat(path, &st) == 0 && (lstat(kept, &st) == 0 || jk_fs_mkdir_parent(kept) < 0 || jk_fs_rename(path, kept) < 0)) say(why, cap, "the damaged %s could not be kept", rel);
    else if (jk_fs_rename(part, path) < 0) say(why, cap, "%s could not be put in place", rel);
    else rc = 0;
    if (rc) (void)unlink(part);
    index_free(&ix);
    return rc;
}
