/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* JKIV launcher state machine, install and PLAY composition (design sections 3-7). */
#define _POSIX_C_SOURCE 200809L
#include "jkiv_app.h"
#include "jk_art.h"
#include "jk_dxcache.h"
#include "jk_fs.h"
#include "jk_loader.h"
#include "jk_release_key.h"
#include "jk_seed.h"
#include "jk_sha256.h"
#include "jk_strings.h"
#include "jk_support.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static const char *const GKEY[JKIV_NGAMES] = { "gtaiv", "vc" };
static const char *const GLEAF[JKIV_NGAMES] = { "GTAIV", "VC" };
static const char *const GNAME[JKIV_NGAMES] = { "GTA IV", "Vice City Nextgen" };

/* ---- small helpers ---------------------------------------------------------- */

static void logf_(JkivApp *a, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void logf_(JkivApp *a, const char *fmt, ...)
{
    char line[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (a->s->log) a->s->log(a->s->ctx, line);
    if (a->m.logs_on && a->s->logs_dir) jk_log_event(a->s->logs_dir, line);   /* design 4.3: logs off writes nothing */
}

static int pathf(char *out, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static int pathf(char *out, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out, cap, fmt, ap);
    va_end(ap);
    return n < 0 || (size_t)n >= cap ? -1 : 0;
}

static int write_text(const char *path, const char *text)
{
    if (jk_fs_mkdir_parent(path) != 0) return -1;
    return jk_fs_write_atomic(path, text, strlen(text));
}

static int ini_int(const char *path, const char *key, int def)
{
    size_t len = 0;
    char *d = jk_fs_read(path, 65536, &len);
    if (!d) return def;
    int v = def;
    size_t kl = strlen(key);
    for (char *p = d; p && *p;) {
        if (!strncmp(p, key, kl) && p[kl] == '=') { v = atoi(p + kl + 1); break; }
        p = strchr(p, '\n');
        if (p) p++;
    }
    free(d);
    return v;
}

int jkiv_layout_make(const char *root, const char *sys, const char *logs)
{
    static const char *const SUB[] = {
        "engine", "prefixes", "profiles", "games/gtaiv", "games/vc", "backup", "state", "cache/gtaiv", "cache/vc", "runtime", NULL
    };
    char p[512];
    int rc = 0;
    if (jk_fs_mkdir_p(root) != 0) rc = -1;
    for (int g = 0; g < JKIV_NGAMES; g++)
        if (pathf(p, sizeof p, "%s/%s", root, GLEAF[g]) == 0) {
            char found[512], other[512];
            if (jkiv_find_dir(root, GLEAF[g], found, sizeof found, other, sizeof other) == 0 && jk_fs_mkdir_p(p) != 0) rc = -1;
        }
    for (int g = 0; g < JKIV_NGAMES; g++)   /* r12: the player's own saves go here (copied in at PLAY) */
        if (pathf(p, sizeof p, "%s/Import/%s", root, GLEAF[g]) != 0 || jk_fs_mkdir_p(p) != 0) rc = -1;
    for (const char *const *s = SUB; *s; s++)
        if (pathf(p, sizeof p, "%s/%s", sys, *s) != 0 || jk_fs_mkdir_p(p) != 0) rc = -1;
    if (jk_fs_mkdir_p(logs) != 0) rc = -1;
    (void)jkiv_open_player_dirs(root, logs);
    return rc;
}

int jkiv_open_player_dirs(const char *root, const char *logs)
{
    char p[1024];
    int bad = 0;
    if (root && jk_fs_open_dir(root) != 0) bad++;
    for (int g = 0; root && g < JKIV_NGAMES; g++) {
        char dir[1024], other[1024];
        if (jkiv_find_dir(root, GLEAF[g], dir, sizeof dir, other, sizeof other) == 0) continue;
        if (jk_fs_open_dir(dir) != 0) bad++;
        if (pathf(p, sizeof p, "%s/plugins", dir) == 0 && jk_fs_is_dir(p) && jk_fs_open_dir(p) != 0) bad++;
        if (pathf(p, sizeof p, "%s/Import/%s", root, GLEAF[g]) == 0 && jk_fs_is_dir(p) && jk_fs_open_dir(p) != 0) bad++;
    }
    if (root && pathf(p, sizeof p, "%s/Import", root) == 0 && jk_fs_is_dir(p) && jk_fs_open_dir(p) != 0) bad++;
    if (logs && jk_fs_is_dir(logs) && jk_fs_open_dir(logs) != 0) bad++;
    return bad;
}

/* ---- paths ------------------------------------------------------------------- */

static void prefix_dir(const JkivApp *a, int g, char *out, size_t cap) { pathf(out, cap, "%s/prefixes/%s", a->s->system_root, GKEY[g]); }
static void save_game_settings(JkivApp *a, int g);
static int ci_path(const char *dir, const char *rel, char *out, size_t cap);
static int aside_count(const JkivApp *a, int g);
static void stamp_now(JkivApp *a, char *out, size_t cap);
static void game_state(const JkivApp *a, int g, const char *f, char *out, size_t cap) { pathf(out, cap, "%s/games/%s/%s", a->s->system_root, GKEY[g], f); }
static void seed_dir(const JkivApp *a, char *out, size_t cap) { pathf(out, cap, "%s/seed", a->s->files_dir); }

static int load_engine(JkivApp *a)
{
    char ini[512], set[512], id[64] = "";
    pathf(ini, sizeof ini, "%s/engines/engines.ini", a->s->files_dir);
    size_t len = 0;
    char *d = jk_fs_read(ini, 65536, &len);
    if (d) {
        char *p = strstr(d, "default");
        if (p && (p = strchr(p, '='))) {
            p++;
            while (*p == ' ') p++;
            size_t n = strcspn(p, " \r\n;");
            if (n < sizeof id) { memcpy(id, p, n); id[n] = 0; }
        }
        free(d);
    }
    if (!id[0]) { snprintf(a->eng_why, sizeof a->eng_why, "no default engine set in engines.ini"); return -1; }
    pathf(set, sizeof set, "%s/engines/%s", a->s->files_dir, id);
    if (jkiv_engine_load(set, &a->eng, a->eng_why, sizeof a->eng_why) != 0) return -1;
    a->eng_ok = 1;
    return 0;
}

/* ---- the game views ------------------------------------------------------------ */

/* 1.0.8.0 only: the vcfast.asi in the game folder is this package's for this game (the record alone does not say so: the
 * folder may have been copied in again since) */
static int vcfast_in_place(const JkivApp *a, int g)
{
    const JkivGameView *v = &a->m.g[g];
    char name[32], src[512], sha[65], got[65], p[1024];
    if (!v->exe.recommended || !v->exe.variant) return 1;
    snprintf(name, sizeof name, "vcfast.%s", v->exe.variant);
    if (jkiv_engine_component(&a->eng, name, src, sizeof src, sha) != 0) return 1;   /* not shipped: nothing to compare */
    return pathf(p, sizeof p, "%s/vcfast.asi", v->dir) == 0 && jk_fs_sha256(p, got, NULL) == 0 && !strcmp(got, sha);
}

static void expected_install(const JkivApp *a, int g, char *out, size_t cap)
{
    const JkivGameView *v = &a->m.g[g];
    char path[512], sha[65] = "-", asi[65] = "-", seed[65] = "-", sp[512];
    (void)jkiv_engine_component(&a->eng, "client", path, sizeof path, sha);
    if (v->exe.recommended && v->exe.variant) {
        char name[32];
        snprintf(name, sizeof name, "vcfast.%s", v->exe.variant);
        if (jkiv_engine_component(&a->eng, name, path, sizeof path, asi) != 0) snprintf(asi, sizeof asi, "-");
    }
    seed_dir(a, sp, sizeof sp);
    char ix[600];
    pathf(ix, sizeof ix, "%s/index.txt", sp);
    if (jk_fs_sha256(ix, seed, NULL) != 0) snprintf(seed, sizeof seed, "-");
    snprintf(out, cap, "set %s\nclient %s\nasi %s\nexe %s\nseed %s\n", a->eng.id, sha, asi, v->exe.sha, seed);
}

static int ff_list(const JkivApp *a, int g, char ***rel, char ***sha)
{
    char p[512];
    pathf(p, sizeof p, "%s/fusionfix/%s/files.txt", a->s->files_dir, GKEY[g]);
    size_t len = 0;
    char *d = jk_fs_read(p, 1 << 20, &len);
    if (!d) return 0;
    int n = 0, capn = 4096;   /* FusionFix ships hundreds of update/ files */
    *rel = calloc((size_t)capn, sizeof **rel);
    *sha = calloc((size_t)capn, sizeof **sha);
    char *save = NULL;
    for (char *ln = strtok_r(d, "\n", &save); ln && *rel && *sha && n < capn; ln = strtok_r(NULL, "\n", &save)) {
        char h[80], r[400];
        if (sscanf(ln, "%79s %399[^\r\n]", h, r) == 2 && strlen(h) == 64 && !strstr(r, "..") && r[0] != '/') {
            (*rel)[n] = strdup(r);
            (*sha)[n] = strdup(h);
            n++;
        }
    }
    free(d);
    return n;
}

static void ff_free(char **rel, char **sha, int n)
{
    for (int i = 0; i < n; i++) { free(rel ? rel[i] : NULL); free(sha ? sha[i] : NULL); }
    free(rel); free(sha);
}

static int has_ci(const char *dir, const char *rel)
{
    char p[1024];
    if (jk_fs_join(p, sizeof p, dir, rel) != 0) return 0;
    if (jk_fs_exists(p)) return 1;
    /* letter case of the last part only */
    char d[1024];
    jkiv_cpy(d, sizeof d, p);
    char *slash = strrchr(d, '/');
    if (!slash) return 0;
    *slash = 0;
    DIR *dp = opendir(d);
    if (!dp) return 0;
    struct dirent *e;
    int found = 0;
    while ((e = readdir(dp))) if (!strcasecmp(e->d_name, slash + 1)) { found = 1; break; }
    closedir(dp);
    return found;
}

static void ff_detect(JkivApp *a, int g)
{
    JkivGameView *v = &a->m.g[g];
    char **rel = NULL, **sha = NULL;
    int n = ff_list(a, g, &rel, &sha);
    v->ff_shipped = n > 0;
    int all = n > 0;
    for (int i = 0; i < n && all; i++) {
        char p[1024], got[65];
        if (jk_fs_join(p, sizeof p, v->dir, rel[i]) != 0 || jk_fs_sha256(p, got, NULL) != 0 || strcmp(got, sha[i])) all = 0;
    }
    ff_free(rel, sha, n);
    if (all) v->ff = JKIV_FF_JKIV;
    else if (has_ci(v->dir, "plugins/GTAIV.EFLC.FusionFix.asi") || has_ci(v->dir, "GTAIV.EFLC.FusionFix.asi")) v->ff = JKIV_FF_YOURS;
    else v->ff = JKIV_FF_NONE;
}

/* install.txt = the record (compared with the package) + "journal ..." lines (every game-folder file JKIV changed,
 * path + sha before/after + backup, design 5.2), which the comparison skips */
static void strip_journal(char *t)
{
    char *w = t;
    for (char *r = t; *r;) {
        char *nl = strchr(r, '\n');
        size_t n = nl ? (size_t)(nl - r) + 1 : strlen(r);
        if (strncmp(r, "journal ", 8)) { memmove(w, r, n); w += n; }
        r += n;
    }
    *w = 0;
}

static int aside_name(int where, const char *n);
/* r14's set-aside list (moved at PLAY): plugins/ names, and the folder's own (where 0) */
static int aside_moved(int where, const char *n) { return where <= 1 && aside_name(where, n); }
/* the r14 set-aside candidates still in the folder or its plugins/ (moved at the next PLAY) */
static void aside_pending(const JkivGameView *v, char *list, size_t cap)
{
    list[0] = 0;
    if (v->found != 1 || !v->dir[0]) return;
    for (int w = 0; w < 2; w++) {
        char dir[1024];
        if (w == 0) jkiv_cpy(dir, sizeof dir, v->dir);
        else if (ci_path(v->dir, "plugins", dir, sizeof dir) != 0 || !jk_fs_is_dir(dir)) continue;
        DIR *dp = opendir(dir);
        if (!dp) continue;
        struct dirent *e;
        while ((e = readdir(dp))) {
            if (!aside_name(w, e->d_name)) continue;
            size_t l = strlen(list), nl = strlen(e->d_name);
            if (l + nl + 3 >= cap) continue;
            if (l) { memcpy(list + l, ", ", 2); l += 2; }
            memcpy(list + l, e->d_name, nl + 1);
        }
        closedir(dp);
    }
}

/* r17: the Games for Windows Live replacement (owner 2026-12-18: JKIV ships Ultimate ASI Loader and XLivelessAddon; the
 * console showed UAL alone stops 1.0.8.0 with a fatal error). Owner (r17 requirement 5): files of value to our work are
 * laid on at PLAY like vcfast.asi. For a 1.0.8.0 exe that imports xlive.dll (IV image in GTA IV, VCANGE image in VC),
 * with the set's switch on ([cap] asi_loader = 1), each of these is made JKIV's when it is missing or different:
 *   xlive.dll                    Ultimate ASI Loader   (component asi_loader)
 *   plugins/XLivelessAddon.asi   XLivelessAddon        (component xliveless; an addon already in the folder itself is
 *                                                       the one replaced, so it never loads twice)
 *   plugins/XLivelessAddon.ini   the stock pack ini    (component xliveless_ini, next to the addon; only when the
 *                                                       player has none, so the player's settings survive)
 * The file name of a file already there (any letter case) is kept. A different file there is backed up first
 * (System/backup/<g>/<stamp>/...) and journaled; REMOVE puts the player's file back exactly, or takes JKIV's out. */
static int xlive_set_ok(const JkivApp *a, int g)
{
    const JkivGameView *v = &a->m.g[g];
    if (!a->eng_ok || !a->eng.cap_asi_loader || v->found != 1) return 0;
    if (v->exe.state != JKIV_EXE_OK || !v->exe.recommended || !v->exe.variant) return 0;
    if (strcmp(v->exe.variant, g == JKIV_VC ? "vc" : "iv")) return 0;
    return v->exe.imports_xlive;
}

static int comp_ok(const JkivApp *a, const char *name)
{
    char src[512], sha[65];
    return jkiv_engine_component(&a->eng, name, src, sizeof src, sha) == 0;
}

/* the three places (relative to the game folder), each keeping the spelling of a file already there */
static void xlive_targets(const JkivGameView *v, char xl[300], char asi[300], char ini[300])
{
    char real[1024];
    const char *b;
    snprintf(xl, 300, "xlive.dll");
    if (ci_path(v->dir, "xlive.dll", real, sizeof real) == 0 && (b = strrchr(real, '/'))) snprintf(xl, 300, "%s", b + 1);
    char pd[256] = "plugins", pl[1024];
    if (ci_path(v->dir, "plugins", pl, sizeof pl) == 0 && jk_fs_is_dir(pl) && (b = strrchr(pl, '/'))) snprintf(pd, sizeof pd, "%s", b + 1);
    char dir[256];
    snprintf(dir, sizeof dir, "%s", pd);
    snprintf(asi, 300, "%s/XLivelessAddon.asi", pd);
    char rel[300];
    snprintf(rel, sizeof rel, "%s/XLivelessAddon.asi", pd);
    if (ci_path(v->dir, rel, real, sizeof real) == 0 && (b = strrchr(real, '/'))) snprintf(asi, 300, "%s/%s", pd, b + 1);
    else if (ci_path(v->dir, "XLivelessAddon.asi", real, sizeof real) == 0 && (b = strrchr(real, '/'))) {
        snprintf(asi, 300, "%s", b + 1);   /* the player's addon in the folder itself */
        dir[0] = 0;
    }
    snprintf(rel, sizeof rel, "%s%sXLivelessAddon.ini", dir, dir[0] ? "/" : "");
    snprintf(ini, 300, "%s", rel);
    if (ci_path(v->dir, rel, real, sizeof real) == 0 && (b = strrchr(real, '/'))) snprintf(ini, 300, "%s%s%s", dir, dir[0] ? "/" : "", b + 1);
}

/* 1: <dir>/<rel> is missing or not the component's file */
static int overlay_needed(const JkivApp *a, int g, const char *comp, const char *rel)
{
    char src[512], sha[65], dst[1024], got[65];
    if (jkiv_engine_component(&a->eng, comp, src, sizeof src, sha) != 0 || jk_fs_join(dst, sizeof dst, a->m.g[g].dir, rel) != 0) return 0;
    return !(jk_fs_exists(dst) && jk_fs_sha256(dst, got, NULL) == 0 && !strcmp(got, sha));
}

/* what PLAY would lay on (each file hashed once): *loader = xlive.dll, *xla = the addon or (when the player has none) the ini */
static void xlive_plan(const JkivApp *a, int g, int *loader, int *xla)
{
    char xl[300], asi[300], ini[300], ip[1024];
    *loader = *xla = 0;
    if (!xlive_set_ok(a, g)) return;
    xlive_targets(&a->m.g[g], xl, asi, ini);
    *loader = overlay_needed(a, g, "asi_loader", xl);
    int ini_missing = jk_fs_join(ip, sizeof ip, a->m.g[g].dir, ini) == 0 && !jk_fs_exists(ip);
    *xla = overlay_needed(a, g, "xliveless", asi) || (ini_missing && comp_ok(a, "xliveless_ini"));
}

/* install.txt: one more "journal ..." line (the record part stays as it is) */
static int journal_add(JkivApp *a, int g, const char *line)
{
    char ip[512];
    game_state(a, g, "install.txt", ip, sizeof ip);
    size_t ol = 0;
    char *old = jk_fs_read(ip, 1 << 20, &ol);
    size_t cap = (old ? ol : 0) + strlen(line) + 2;
    char *t = malloc(cap);
    if (!t) { free(old); return -1; }
    size_t n = old ? (size_t)snprintf(t, cap, "%s", old) : 0;
    if (n && t[n - 1] != '\n') t[n++] = '\n';
    snprintf(t + n, cap - n, "%s", line);
    free(old);
    int rc = write_text(ip, t);
    free(t);
    return rc;
}

static int backup_path(JkivApp *a, int g, const char *stamp, const char *rel, char *out, size_t cap, char *bk, size_t bkcap);
static int ini_value(const char *path, const char *key, char *out, size_t cap);
static const char *const ZP_INI[] = { "plugins/ZolikaPatch.ini", "ZolikaPatch.ini", NULL };
static int zolika_undo(JkivApp *a, int g);
static void newest_save(const char *dir, int depth, time_t *best, char *out, size_t cap);
static int count_saves(const char *dir, int depth);
static int is_save(const char *n);

/* lay component comp on <game dir>/<rel>. Order (review #5): a different file there is backed up, then the journal line
 * is written (no line = nothing replaced: the player's file stays), then JKIV's copy goes in; a failed copy puts the
 * player's file back from its backup. A folder JKIV makes for it is journaled too (REMOVE takes it out when empty).
 * 1 laid on, 0 already JKIV's, -1 failed */
static int overlay_file(JkivApp *a, int g, const char *comp, const char *rel)
{
    JkivGameView *v = &a->m.g[g];
    char src[512], sha[65], dst[1024], stamp[40], before[65] = "none", bk[600] = "-", bfull[1024] = "", line[1000], got[65];
    if (!overlay_needed(a, g, comp, rel)) return 0;
    if (jkiv_engine_component(&a->eng, comp, src, sizeof src, sha) != 0 || jk_fs_join(dst, sizeof dst, v->dir, rel) != 0) return -1;
    stamp_now(a, stamp, sizeof stamp);
    const char *sl = strchr(rel, '/');
    if (sl && (size_t)(sl - rel) < 256) {
        char top[256], tp[1300];
        memcpy(top, rel, (size_t)(sl - rel)); top[sl - rel] = 0;
        if (pathf(tp, sizeof tp, "%s/%s", v->dir, top) == 0 && !jk_fs_is_dir(tp)) {
            snprintf(line, sizeof line, "journal %s/ before none after dir backup - at %s\n", top, stamp);
            if (journal_add(a, g, line) != 0) return -1;
        }
    }
    if (jk_fs_exists(dst)) {
        if (jk_fs_sha256(dst, got, NULL) != 0) return -1;
        snprintf(before, sizeof before, "%s", got);
        if (backup_path(a, g, stamp, rel, bfull, sizeof bfull, bk, sizeof bk) != 0 || jk_fs_mkdir_parent(bfull) != 0
            || jk_fs_copy_checked(dst, bfull, got) != 0)
            return -1;
    }
    snprintf(line, sizeof line, "journal %s before %s after %s backup %s at %s\n", rel, before, sha, bk, stamp);
    if (journal_add(a, g, line) != 0) { logf_(a, "%s %s: journal not written, %s left as it is", comp, GKEY[g], rel); return -1; }
    if (jk_fs_mkdir_parent(dst) != 0 || jk_fs_copy_checked(src, dst, sha) != 0) {
        if (strcmp(before, "none")) (void)jk_fs_copy_checked(bfull, dst, before);
        else (void)jk_fs_remove(dst);
        return -1;
    }
    logf_(a, "%s %s: %s laid on (%.8s, was %.8s)", comp, GKEY[g], rel, sha, before);
    return 1;
}

/* review #8: the first time XLivelessAddon goes into a folder that had none, the game starts keeping its saves in the
 * ini's CustomSavePath (stock "Profiles"). When that folder has no save yet and the prefix's save folder has some, they
 * are COPIED there (the originals stay); each copy is journaled in games/<g>/saves-copied.txt */
static void xla_copy_saves(JkivApp *a, int g, const char *inirel)
{
    JkivGameView *v = &a->m.g[g];
    char ini[1024], val[256], xp[1024], pd[512], users[700], from[1024] = "", stamp[40], jp[512];
    time_t best = -1;
    if (jk_fs_join(ini, sizeof ini, v->dir, inirel) != 0 || ini_value(ini, "CustomSavePath", val, sizeof val) != 0 || !val[0]
        || strchr(val, ':') || strstr(val, "..") || val[0] == '/' || val[0] == '\\')
        return;
    for (char *c = val; *c; c++) if (*c == '\\') *c = '/';
    if (ci_path(v->dir, val, xp, sizeof xp) != 0 && pathf(xp, sizeof xp, "%s/%s", v->dir, val) != 0) return;
    if (jk_fs_is_dir(xp) && count_saves(xp, 0) > 0) return;
    prefix_dir(a, g, pd, sizeof pd);
    if (pathf(users, sizeof users, "%s/drive_c/users", pd) != 0) return;
    newest_save(users, 0, &best, from, sizeof from);
    if (!from[0] || jk_fs_mkdir_p(xp) != 0) return;
    stamp_now(a, stamp, sizeof stamp);
    game_state(a, g, "saves-copied.txt", jp, sizeof jp);
    DIR *dp = opendir(from);
    if (!dp) return;
    struct dirent *e;
    char add[4096] = "";
    size_t al = 0;
    int n = 0;
    while ((e = readdir(dp))) {
        char s[1300], d[1300], sha[65];
        struct stat st;
        if (!is_save(e->d_name) || pathf(s, sizeof s, "%s/%s", from, e->d_name) != 0 || lstat(s, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (pathf(d, sizeof d, "%s/%s", xp, e->d_name) != 0 || jk_fs_exists(d) || jk_fs_sha256(s, sha, NULL) != 0) continue;
        if (jk_fs_copy_checked(s, d, sha) != 0) continue;
        n++;
        if (al + 200 < sizeof add) al += (size_t)snprintf(add + al, sizeof add - al, "copy %s/%s sha %s from the prefix at %s\n", val, e->d_name, sha, stamp);
    }
    closedir(dp);
    if (!n) return;
    size_t ol = 0;
    char *old = jk_fs_read(jp, 1 << 20, &ol);
    size_t cap = (old ? ol : 0) + al + 2;
    char *nt = malloc(cap);
    if (nt) { snprintf(nt, cap, "%s%s", old ? old : "", add); if (write_text(jp, nt) != 0) logf_(a, "saves %s: copy journal not written", GKEY[g]); }
    free(nt); free(old);
    logf_(a, "saves %s: %d saves copied from the prefix into %s (originals kept)", GKEY[g], n, val);
}

/* how many files were laid on now (names added to list), -1 failed */
static int put_loader(JkivApp *a, int g, char *list, size_t cap)
{
    JkivGameView *v = &a->m.g[g];
    if (!xlive_set_ok(a, g)) return 0;
    char t[3][300];
    xlive_targets(v, t[0], t[1], t[2]);
    int had_addon = jkiv_has_xliveless(v->dir), addon_new = 0;
    static const char *const COMP[3] = { "asi_loader", "xliveless", "xliveless_ini" };
    int n = 0;
    for (int i = 0; i < 3; i++) {
        if (!comp_ok(a, COMP[i])) continue;
        char ex[1024];
        if (i == 2 && jk_fs_join(ex, sizeof ex, v->dir, t[i]) == 0 && jk_fs_exists(ex)) continue;   /* the player's ini stays */
        int r = overlay_file(a, g, COMP[i], t[i]);
        if (r < 0) return -1;
        if (i == 1 && r) addon_new = !had_addon;
        if (r && list) {
            const char *b = strrchr(t[i], '/');
            snprintf(list + strlen(list), cap - strlen(list), "%s%s", list[0] ? ", " : "", b ? b + 1 : t[i]);
        }
        n += r;
    }
    if (addon_new) xla_copy_saves(a, g, t[2]);
    v->loader_put = v->xla_put = 0;
    if (n) {
        v->no_asi_loader = v->loader_missing = 0;
        v->iv_req = jkiv_iv_requirements(v->dir, &v->exe);
    }
    return n;
}

static void scan_game(JkivApp *a, int g)
{
    JkivGameView *v = &a->m.g[g];
    v->found = jkiv_find_dir(a->s->product_root, GLEAF[g], v->dir, sizeof v->dir, v->other, sizeof v->other);
    jkiv_exe_inspect(v->dir, &v->exe);
    if (v->exe.state == JKIV_EXE_NONE && v->found == 1) {
        /* an empty folder made by the launcher is "not found" for the player */
    }
    v->req_missing = g == JKIV_VC ? jkiv_vc_requirements(v->dir, &v->exe) : 0;
    /* the extra patches (vcfast.asi) load through an ASI loader (Ultimate ASI Loader as xlive.dll or dinput8.dll) */
    v->no_asi_loader = v->exe.state == JKIV_EXE_OK && !jkiv_asi_loader_present(v->dir, &v->exe);
    v->iv_req = g == JKIV_GTAIV ? jkiv_iv_requirements(v->dir, &v->exe) : 0;
    xlive_plan(a, g, &v->loader_put, &v->xla_put);
    if (g == JKIV_VC && v->loader_put) v->req_missing &= ~JKIV_REQ_LOADER;   /* r17: PLAY supplies the ASI loader */
    if (xlive_set_ok(a, g) && comp_ok(a, "xliveless")) v->iv_req = 0;   /* JKIV lays the addon on at PLAY: refused only when it cannot */
    v->loader_missing = g == JKIV_GTAIV && v->exe.recommended && v->no_asi_loader && !v->loader_put;
    /* r17: plugins known to crash on PS4: the ones r14 sets aside at PLAY are named as such, the rest only warned about */
    (void)jkiv_plugin_check(v->dir, v->plugins_warn, sizeof v->plugins_warn, aside_moved);
    aside_pending(v, v->aside_warn, sizeof v->aside_warn);
    /* r17: another Ultimate ASI Loader under a proxy name this exe loads, next to xlive.dll: every ASI would load twice.
     * PLAY sets it aside when JKIV lays its own loader on (review #6); the line says so until then */
    v->other_loader[0] = 0;
    if (v->exe.state == JKIV_EXE_OK && (v->loader_put || has_ci(v->dir, "xlive.dll")))
        (void)jkiv_other_ual(v->dir, v->exe.ual_imports, v->other_loader, sizeof v->other_loader);
    char st[512];
    game_state(a, g, "settings.ini", st, sizeof st);
    /* r11 (owner): Up to 60 FPS is the default. Settings without fpsv=2 hold the old default (30): moved to 60
     * once and saved; a choice made after that (saved with fpsv=2) is kept. */
    int fpsv = ini_int(st, "fpsv", 0);
    v->fps60 = fpsv >= 2 ? ini_int(st, "fps60", 1) == 1 : 1;
    v->hud = ini_int(st, "hud", 0) == 1;
    if (!a->eng.cap_fps60) v->fps60 = 0;
    if (!a->eng.cap_fps30) v->fps60 = a->eng.cap_fps60 ? 1 : 0;
    if (!a->eng.cap_hud) v->hud = 0;
    /* r17: one frame mode (cap fps30 = 0): a saved r16 "30 FPS lock" resolves to it and is saved so */
    int stale30 = fpsv >= 2 && !a->eng.cap_fps30 && ini_int(st, "fps60", 1) != 1;
    if ((fpsv < 2 || stale30) && jk_fs_exists(st)) save_game_settings(a, g);
    v->installed = JKIV_INST_NONE;
    if (a->eng_ok && v->exe.state == JKIV_EXE_OK) {
        char want[1024], ip[512];
        expected_install(a, g, want, sizeof want);
        game_state(a, g, "install.txt", ip, sizeof ip);
        size_t len = 0;
        char *have = jk_fs_read(ip, 65536, &len);
        char pd[512];
        prefix_dir(a, g, pd, sizeof pd);
        char sd[512];
        seed_dir(a, sd, sizeof sd);
        if (have) strip_journal(have);
        if (have && !strcmp(have, want) && jk_seed_state(sd, pd) == 1 && vcfast_in_place(a, g)) v->installed = JKIV_INST_OK;
        else if (have) v->installed = JKIV_INST_UPDATE;
        free(have);
    }
    ff_detect(a, g);
    v->set_aside = aside_count(a, g);
}

static void count_logs_dir(const char *dir, int *n, long long *bytes)
{
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[1024];
        if (jk_fs_join(p, sizeof p, dir, e->d_name) != 0) continue;
        if (jk_fs_is_dir(p)) count_logs_dir(p, n, bytes);
        else { (*n)++; long long s = jk_fs_size(p); if (s > 0) *bytes += s; }
    }
    closedir(dp);
}

static void count_logs(JkivApp *a)
{
    a->m.log_files = 0;
    a->m.log_bytes = 0;
    count_logs_dir(a->s->logs_dir, &a->m.log_files, &a->m.log_bytes);
}

static void refresh(JkivApp *a)
{
    for (int g = 0; g < JKIV_NGAMES; g++) scan_game(a, g);
    char p[512];
    pathf(p, sizeof p, "%s/settings.ini", a->s->system_root);
    a->m.logs_on = a->eng.cap_logs && ini_int(p, "logs", 0) == 1;
    a->m.cheats_on = a->eng.cap_cheats && ini_int(p, "cheats", 0) == 1;   /* r17: default off */
    count_logs(a);
}

static void save_game_settings(JkivApp *a, int g)
{
    char p[512], t[64];
    game_state(a, g, "settings.ini", p, sizeof p);
    snprintf(t, sizeof t, "fps60=%d\nhud=%d\nfpsv=2\n", a->m.g[g].fps60, a->m.g[g].hud);
    if (write_text(p, t) != 0) logf_(a, "settings not saved: %s", p);
}

static void save_logs_setting(JkivApp *a)
{
    char p[512], t[32];
    pathf(p, sizeof p, "%s/settings.ini", a->s->system_root);
    snprintf(t, sizeof t, "logs=%d\ncheats=%d\n", a->m.logs_on, a->m.cheats_on);
    if (write_text(p, t) != 0) logf_(a, "settings not saved: %s", p);
}

/* ---- drawing during long actions ------------------------------------------------- */

static void present(JkivApp *a)
{
    if (!a->frame) return;
    jkiv_draw(a->frame, &a->m);
    if (a->s->present) (void)a->s->present(a->s->ctx, a->frame);
}

static void on_progress(void *ctx, int done, int total, const char *file)
{
    JkivApp *a = ctx;
    (void)file;
    a->m.prog_done = done;
    a->m.prog_total = total;
    static uint64_t last;
    uint64_t now = a->s->now_ns ? a->s->now_ns(a->s->ctx) : 0;
    if (now - last > 50000000ull || done == total) { last = now; present(a); }
}

static void fs_tick(void *ctx, long long done)
{
    (void)done;
    JkivApp *a = ctx;
    if (a->m.prog_total <= 0 || a->m.prog_done < a->m.prog_total) a->m.prog_done++;   /* never past 100 % */
    present(a);
}

/* ---- install (design 5.2) ------------------------------------------------------------ */

static int message(JkivApp *a, const char *head, int bad, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static int message(JkivApp *a, const char *head, int bad, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->m.msg, sizeof a->m.msg, fmt, ap);
    va_end(ap);
    jkiv_cpy(a->m.msg_head, sizeof a->m.msg_head, head);
    a->m.msg_bad = bad;
    if (a->m.screen != JKS_MESSAGE) a->m.back = a->m.screen == JKS_SETUP ? JKS_HOME : a->m.screen;
    a->m.screen = JKS_MESSAGE;
    logf_(a, "message %s: %s", head, a->m.msg);
    return -1;
}

/* System/backup/<g>/<stamp>[-N]/<rel> that does not exist yet (a backup is never overwritten); bk = the part after
 * System/ */
static int backup_path(JkivApp *a, int g, const char *stamp, const char *rel, char *out, size_t cap, char *bk, size_t bkcap)
{
    for (int n = 1; n < 100; n++) {
        char st[96];
        if (n == 1) snprintf(st, sizeof st, "%s", stamp); else snprintf(st, sizeof st, "%s-%d", stamp, n);
        if (pathf(bk, bkcap, "backup/%s/%s/%s", GKEY[g], st, rel) != 0 || pathf(out, cap, "%s/%s", a->s->system_root, bk) != 0) return -1;
        if (!jk_fs_exists(out)) return 0;
    }
    return -1;
}

/* copy src (sha want) to dst; a different file there is backed up first. before = its sha or "none",
 * bk = its backup (relative to System) or "-" */
static int backup_then_copy(JkivApp *a, int g, const char *src, const char *dst, const char *want, const char *stamp, const char *rel,
                            char before[65], char *bk, size_t bkcap)
{
    char got[65];
    snprintf(before, 65, "none");
    jkiv_cpy(bk, bkcap, "-");
    if (jk_fs_exists(dst)) {
        if (jk_fs_sha256(dst, got, NULL) != 0) return -1;   /* cannot be read, so cannot be backed up: it stays */
        snprintf(before, 65, "%s", got);
        if (strcmp(got, want)) {
            char b[1024];
            if (backup_path(a, g, stamp, rel, b, sizeof b, bk, bkcap) != 0 || jk_fs_mkdir_parent(b) != 0 || jk_fs_copy_checked(dst, b, got) != 0)
                return -1;
            logf_(a, "backup %s -> %s", rel, b);
        }
    }
    if (jk_fs_mkdir_parent(dst) != 0) return -1;
    return jk_fs_copy_checked(src, dst, want);
}

static void stamp_now(JkivApp *a, char *out, size_t cap)
{
    out[0] = 0;
    if (a->s->wall_time) (void)a->s->wall_time(a->s->ctx, out, cap);
    if (!out[0]) snprintf(out, cap, "nostamp");
}

static int install_game(JkivApp *a, int g)
{
    JkivGameView *v = &a->m.g[g];
    char pd[512], sd[512], why[300] = "";
    prefix_dir(a, g, pd, sizeof pd);
    seed_dir(a, sd, sizeof sd);
    a->m.screen = JKS_SETUP;
    jkiv_cpy(a->m.prog_what, sizeof a->m.prog_what, g == JKIV_GTAIV ? "GTA IV" : "VICE CITY");
    a->m.prog_done = 0;
    a->m.prog_total = 0;
    present(a);
    /* 1. the Wine prefix */
    int ss = jk_seed_state(sd, pd);
    if (ss < 0) return message(a, "E401", 1, "%s", JK_S_E401);
    if (ss == 0) {
        if (a->s->free_bytes) {
            long long fb = a->s->free_bytes(a->s->ctx, a->s->system_root);
            if (fb >= 0 && fb < 500LL * 1024 * 1024) return message(a, "E220", 1, JK_S_E220, 500LL, fb / (1024 * 1024));
        }
        int rc = jk_seed_import(sd, a->s->app_roots, a->s->napp_roots, pd, on_progress, a, why, sizeof why);
        logf_(a, "seed %s rc=%d %s", GKEY[g], rc, why);
        if (rc < 0) return message(a, "E301", 1, "%s %s", JK_S_E301, JK_S_NOTHING_CHANGED);
    }
    jk_fs_tick_fn = fs_tick;
    jk_fs_tick_ctx = a;
    char stamp[40];
    stamp_now(a, stamp, sizeof stamp);
    /* 2. the D3D9 client into the prefix */
    char src[512], sha[65], dst[1024];
    if (jkiv_engine_component(&a->eng, "client", src, sizeof src, sha) != 0) { jk_fs_tick_fn = NULL; return message(a, "E401", 1, "%s", JK_S_E401); }
    pathf(dst, sizeof dst, "%s/drive_c/windows/syswow64/d3d9.dll", pd);
    if (jk_fs_mkdir_parent(dst) != 0 || jk_fs_copy_checked(src, dst, sha) != 0) { jk_fs_tick_fn = NULL; return message(a, "E310", 1, "%s", JK_S_E310); }
    /* 3. dxvk confs into System/engine */
    for (int i = 0; i < a->eng.n; i++) {
        const JkivLine *L = &a->eng.lines[i];
        if (strcmp(L->sec, "component") || strncmp(L->key, "conf", 4)) continue;
        char csrc[512], csha[65], cdst[512];
        if (jkiv_engine_component(&a->eng, L->key, csrc, sizeof csrc, csha) != 0) { jk_fs_tick_fn = NULL; return message(a, "E401", 1, "%s", JK_S_E401); }
        const char *base = strrchr(csrc, '/');
        pathf(cdst, sizeof cdst, "%s/engine/%s", a->s->system_root, base ? base + 1 : csrc);
        if (jk_fs_copy_checked(csrc, cdst, csha) != 0) { jk_fs_tick_fn = NULL; return message(a, "E310", 1, "%s", JK_S_E310); }
    }
    /* 4. the extra patches, only on the recommended image; on any other image a vcfast.asi that JKIV placed (one of
     *    the package's variants) goes to backup so only the general patches load. Every change is journaled. */
    char jnew[1024] = "";
    pathf(dst, sizeof dst, "%s/vcfast.asi", v->dir);
    if (v->exe.recommended && v->exe.variant) {
        char name[32], before[65], bk[600];
        snprintf(name, sizeof name, "vcfast.%s", v->exe.variant);
        if (jkiv_engine_component(&a->eng, name, src, sizeof src, sha) == 0) {
            if (backup_then_copy(a, g, src, dst, sha, stamp, "vcfast.asi", before, bk, sizeof bk) != 0) { jk_fs_tick_fn = NULL; return message(a, "E320", 1, JK_S_E320, GNAME[g]); }
            if (strcmp(before, sha))
                snprintf(jnew, sizeof jnew, "journal vcfast.asi before %s after %s backup %s at %s\n", before, sha, bk, stamp);
        }
    } else if (jk_fs_exists(dst)) {
        char got[65], vsha[65], b[1024], bk[600];
        int ours = 0;
        if (jk_fs_sha256(dst, got, NULL) == 0)
            for (const char *const *n = (const char *const[]){ "vcfast.vc", "vcfast.iv", NULL }; *n; n++)
                if (jkiv_engine_component(&a->eng, *n, src, sizeof src, vsha) == 0 && !strcmp(vsha, got)) ours = 1;
        if (ours) {
            if (backup_path(a, g, stamp, "vcfast.asi", b, sizeof b, bk, sizeof bk) != 0 || jk_fs_mkdir_parent(b) != 0
                || jk_fs_copy_checked(dst, b, got) != 0 || jk_fs_remove(dst) != 0) {
                jk_fs_tick_fn = NULL;
                return message(a, "E320", 1, JK_S_E320, GNAME[g]);
            }
            logf_(a, "general patches: vcfast.asi -> %s", b);
            snprintf(jnew, sizeof jnew, "journal vcfast.asi before %s after removed backup %s at %s\n", got, bk, stamp);
        }
    }
    jk_fs_tick_fn = NULL;
    /* 5. the record + the journal (old lines kept, so RESTORE can put everything back) */
    char want[1024], ip[512];
    expected_install(a, g, want, sizeof want);
    game_state(a, g, "install.txt", ip, sizeof ip);
    size_t ol = 0;
    char *old = jk_fs_read(ip, 1 << 20, &ol);
    size_t cap = strlen(want) + strlen(jnew) + (old ? ol : 0) + 1;
    char *rec = malloc(cap);
    if (!rec) { free(old); return message(a, "E310", 1, "%s", JK_S_E310); }
    size_t rl = (size_t)snprintf(rec, cap, "%s", want);
    for (char *ln = old; ln && *ln;) {
        char *nl = strchr(ln, '\n');
        size_t n = nl ? (size_t)(nl - ln) + 1 : strlen(ln);
        if (!strncmp(ln, "journal ", 8)) { memcpy(rec + rl, ln, n); rl += n; if (!nl) rec[rl++] = '\n'; }
        ln += n;
    }
    free(old);
    rl += (size_t)snprintf(rec + rl, cap - rl, "%s", jnew);
    int wr = write_text(ip, rec);
    free(rec);
    if (wr != 0) return message(a, "E310", 1, "%s", JK_S_E310);
    logf_(a, "installed %s set=%s", GKEY[g], a->eng.id);
    return 0;
}

/* ---- FusionFix (design 7) -------------------------------------------------------------- */

static void add_name(char *list, size_t cap, const char *name);

/* the FusionFix journal: the "put" / "dir" lines so far and the backup set */
static int ff_journal(const char *path, const char *lines, const char *bs)
{
    size_t cap = strlen(lines) + strlen(bs) + 16;
    char *t = malloc(cap);
    if (!t) return -1;
    snprintf(t, cap, "%sbackup %s\n", lines, bs);
    int rc = write_text(path, t);
    free(t);
    return rc;
}

/* r17 (owner requirement 5): a clean folder gets the full JKIV setup with no menu step, so PLAY and RE-APPLY lay JKIV's
 * FusionFix on (sha-checked per files.txt), unless the player chose USE MINE (games/<g>/ff-choice.txt = mine). A
 * different player file is backed up (one backup set per game, the first one kept) and journaled ("put" lines in
 * games/<g>/fusionfix.txt); USE MINE and REMOVE put the player's files back. The player's GTAIV.EFLC.FusionFix.cfg is
 * never replaced: ours goes in only when there is none (the two PLAY line edits apply either way). An existing file is
 * written under its own spelling. Returns how many files were laid on (names in list), -1 failed. */
static int ff_lay_on(JkivApp *a, int g, char *list, size_t lcap)
{
    JkivGameView *v = &a->m.g[g];
    char **rel = NULL, **sha = NULL;
    int n = ff_list(a, g, &rel, &sha);
    if (n <= 0) { ff_free(rel, sha, n); return 0; }
    static char jtext[1 << 18];   /* the journal: one "put" line per file we placed */
    char stamp[40], journal[512], bs[96] = "";
    jtext[0] = 0;
    stamp_now(a, stamp, sizeof stamp);
    size_t jl = 0;
    int rc = 0, laid = 0;
    /* an earlier lay-on: keep its "put" lines and its backup (the player's originals) */
    game_state(a, g, "fusionfix.txt", journal, sizeof journal);
    size_t olen = 0;
    char *old = jk_fs_read(journal, 1 << 20, &olen);
    char *save = NULL;
    for (char *ln = old ? strtok_r(old, "\n", &save) : NULL; ln; ln = strtok_r(NULL, "\n", &save)) {
        if ((!strncmp(ln, "put ", 4) || !strncmp(ln, "dir ", 4)) && jl + strlen(ln) + 2 < sizeof jtext) jl += (size_t)snprintf(jtext + jl, sizeof jtext - jl, "%s\n", ln);
        else if (!strncmp(ln, "backup ", 7) && !bs[0]) jkiv_cpy(bs, sizeof bs, ln + 7);
    }
    free(old);
    if (!bs[0]) snprintf(bs, sizeof bs, "fusionfix-%s", stamp);
    for (int i = 0; i < n && rc == 0; i++) {
        char src[1024], dst[1024], got[65], before[65], bk[600], line[460];
        pathf(src, sizeof src, "%s/fusionfix/%s/%s", a->s->files_dir, GKEY[g], rel[i]);
        if (ci_path(v->dir, rel[i], dst, sizeof dst) != 0 && jk_fs_join(dst, sizeof dst, v->dir, rel[i]) != 0) { rc = -1; break; }
        const char *real = dst + strlen(v->dir) + 1;   /* the spelling on disk: backup, journal and restore use it */
        size_t rl = strlen(rel[i]);
        if (rl > 4 && !strcasecmp(rel[i] + rl - 4, ".cfg") && jk_fs_exists(dst)) continue;   /* the player's settings stay */
        if (jk_fs_exists(dst) && jk_fs_sha256(dst, got, NULL) == 0 && !strcmp(got, sha[i])) continue;   /* already ours: not "put" */
        {   /* a folder JKIV makes (plugins/, update/ ...) goes again at USE MINE / REMOVE when it is empty */
            char top[300], tp[1300];
            size_t tl = strcspn(real, "/");
            if (real[tl] == '/' && tl < sizeof top) {
                memcpy(top, real, tl); top[tl] = 0;
                snprintf(line, sizeof line, "dir %s\n", top);
                if (pathf(tp, sizeof tp, "%s/%s", v->dir, top) == 0 && !jk_fs_is_dir(tp) && !strstr(jtext, line) && jl + strlen(line) < sizeof jtext)
                    jl += (size_t)snprintf(jtext + jl, sizeof jtext - jl, "%s", line);
            }
        }
        /* r21: which backup set, and the files laid on so far, are on disk before the next file is replaced */
        if (ff_journal(journal, jtext, bs) != 0 || backup_then_copy(a, g, src, dst, sha[i], bs, real, before, bk, sizeof bk) != 0) { rc = -1; break; }
        laid++;
        if (list && laid <= 3) add_name(list, lcap, real);
        snprintf(line, sizeof line, "put %s\n", real);
        if (!strstr(jtext, line)) {
            if (jl + strlen(line) >= sizeof jtext) { rc = -1; break; }
            jl += (size_t)snprintf(jtext + jl, sizeof jtext - jl, "%s", line);
        }
    }
    ff_free(rel, sha, n);
    if (laid && ff_journal(journal, jtext, bs) != 0) rc = -1;
    if (laid) logf_(a, "fusionfix %s: %d files laid on", GKEY[g], laid);
    ff_detect(a, g);
    return rc ? -1 : laid;
}

static void ff_choice(const JkivApp *a, int g, char *out, size_t cap) { game_state(a, g, "ff-choice.txt", out, cap); }
static int ff_mine_chosen(const JkivApp *a, int g) { char p[512]; ff_choice(a, g, p, sizeof p); return jk_fs_exists(p); }

static int ff_use_jkiv(JkivApp *a, int g)
{
    char **rel = NULL, **sha = NULL, cp[512];
    int n = ff_list(a, g, &rel, &sha);
    ff_free(rel, sha, n);
    if (n <= 0) return message(a, JK_S_FF_HEAD, 1, "%s", JK_S_FF_NOT_SHIPPED);
    ff_choice(a, g, cp, sizeof cp);
    (void)jk_fs_remove(cp);   /* back to the default: PLAY keeps JKIV's FusionFix in place */
    if (ff_lay_on(a, g, NULL, 0) < 0) return message(a, "E320", 1, JK_S_E320, GNAME[g]);
    return message(a, JK_S_FF_HEAD, 0, "%s", JK_S_FF_DONE);
}

static void restore_tree(JkivApp *a, const char *from, const char *to, const char *rel)
{
    char src[1024];
    if (pathf(src, sizeof src, "%s%s%s", from, rel[0] ? "/" : "", rel) != 0) return;
    DIR *dp = opendir(src);
    if (!dp) return;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char r[1024], s[1024], d[1024];
        if (pathf(r, sizeof r, "%s%s%s", rel, rel[0] ? "/" : "", e->d_name) != 0) continue;
        if (pathf(s, sizeof s, "%s/%s", from, r) != 0 || pathf(d, sizeof d, "%s/%s", to, r) != 0) continue;
        if (jk_fs_is_dir(s)) restore_tree(a, from, to, r);
        else if (jk_fs_mkdir_parent(d) == 0 && jk_fs_copy_checked(s, d, NULL) == 0) logf_(a, "restored %s", r);
    }
    closedir(dp);
}

static int ff_use_mine(JkivApp *a, int g)
{
    JkivGameView *v = &a->m.g[g];
    char journal[512];
    game_state(a, g, "fusionfix.txt", journal, sizeof journal);
    size_t len = 0;
    char *d = jk_fs_read(journal, 1 << 20, &len);
    if (!d) { ff_detect(a, g); return message(a, JK_S_FF_HEAD, 0, "%s", JK_S_FF_DONE); }
    char backup[128] = "";
    char *save = NULL;
    for (char *ln = strtok_r(d, "\n", &save); ln; ln = strtok_r(NULL, "\n", &save)) {
        if (!strncmp(ln, "put ", 4)) {
            char p[1024];
            if (jk_fs_join(p, sizeof p, v->dir, ln + 4) == 0 && jk_fs_safe_path(v->dir, ln + 4) == 0) (void)jk_fs_remove(p);
        } else if (!strncmp(ln, "backup ", 7)) {
            jkiv_cpy(backup, sizeof backup, ln + 7);
        }
    }
    free(d);
    if (backup[0]) {
        char from[512];
        pathf(from, sizeof from, "%s/backup/%s/%s", a->s->system_root, GKEY[g], backup);
        restore_tree(a, from, v->dir, "");
    }
    {   /* r17: the folders JKIV made for its FusionFix go when they are empty again (rmdir never removes a file) */
        size_t l2 = 0;
        char *d2 = jk_fs_read(journal, 1 << 20, &l2);
        char *sv = NULL;
        for (char *ln = d2 ? strtok_r(d2, "\n", &sv) : NULL; ln; ln = strtok_r(NULL, "\n", &sv)) {
            char dp[1024];
            char probe[400];
            snprintf(probe, sizeof probe, "%s/.jkiv-probe", ln + 4);
            if (!strncmp(ln, "dir ", 4) && jk_fs_safe_path(v->dir, probe) == 0 && jk_fs_join(dp, sizeof dp, v->dir, ln + 4) == 0 && rmdir(dp) == 0)
                logf_(a, "fusionfix %s: empty %s removed", GKEY[g], ln + 4);
        }
        free(d2);
    }
    (void)jk_fs_remove(journal);
    ff_detect(a, g);
    return message(a, JK_S_FF_HEAD, 0, "%s", JK_S_FF_DONE);
}

/* ---- REPAIR (SETTINGS > REPAIR) ------------------------------------------------------------ */

static void add_name(char *list, size_t cap, const char *name)
{
    size_t l = strlen(list);
    if (l + strlen(name) + 3 < cap) snprintf(list + l, cap - l, "%s%s", l ? ", " : "", name);
}

/* dst must hold sha: put src there when it does not (no backup: it is JKIV's own file); 1 fixed, 0 fine, -1 error */
static int put_ours(const char *src, const char *dst, const char *sha)
{
    char got[65];
    if (jk_fs_exists(dst) && jk_fs_sha256(dst, got, NULL) == 0 && !strcmp(got, sha)) return 0;
    if (jk_fs_mkdir_parent(dst) != 0 || jk_fs_copy_checked(src, dst, sha) != 0) return -1;
    return 1;
}

int jkiv_app_repair(JkivApp *a, int g)
{
    JkivGameView *v = &a->m.g[g];
    char pd[512], sd[512], ip[512], src[512], sha[65], dst[1024], list[300] = "";
    prefix_dir(a, g, pd, sizeof pd);
    seed_dir(a, sd, sizeof sd);
    game_state(a, g, "install.txt", ip, sizeof ip);
    if (!a->eng_ok || v->exe.state != JKIV_EXE_OK || !jk_fs_exists(ip) || jk_seed_state(sd, pd) != 1) {
        message(a, JK_S_REP_HEAD, 1, "%s", JK_S_REP_NOT_SET_UP);
        return -1;
    }
    int fixed = 0, r;
    /* the graphics layer (the D3D9 client) in the prefix */
    if (jkiv_engine_component(&a->eng, "client", src, sizeof src, sha) == 0 &&
        pathf(dst, sizeof dst, "%s/drive_c/windows/syswow64/d3d9.dll", pd) == 0) {
        if ((r = put_ours(src, dst, sha)) < 0) return message(a, "E310", 1, "%s", JK_S_E310);
        if (r) { fixed++; add_name(list, sizeof list, "d3d9.dll"); }
    }
    /* the dxvk confs */
    for (int i = 0; i < a->eng.n; i++) {
        const JkivLine *L = &a->eng.lines[i];
        if (strcmp(L->sec, "component") || strncmp(L->key, "conf", 4)) continue;
        if (jkiv_engine_component(&a->eng, L->key, src, sizeof src, sha) != 0) continue;
        const char *base = strrchr(src, '/');
        base = base ? base + 1 : src;
        if (pathf(dst, sizeof dst, "%s/engine/%s", a->s->system_root, base) != 0) continue;
        if ((r = put_ours(src, dst, sha)) < 0) return message(a, "E310", 1, "%s", JK_S_E310);
        if (r) { fixed++; add_name(list, sizeof list, base); }
    }
    /* the extra patches (recommended image only); a changed one is kept in the backup first */
    if (v->exe.recommended && v->exe.variant) {
        char name[32], got[65], stamp[40], before[65], bk[600];
        snprintf(name, sizeof name, "vcfast.%s", v->exe.variant);
        if (jkiv_engine_component(&a->eng, name, src, sizeof src, sha) == 0 && pathf(dst, sizeof dst, "%s/vcfast.asi", v->dir) == 0
            && !(jk_fs_exists(dst) && jk_fs_sha256(dst, got, NULL) == 0 && !strcmp(got, sha))) {
            stamp_now(a, stamp, sizeof stamp);
            if (backup_then_copy(a, g, src, dst, sha, stamp, "vcfast.asi", before, bk, sizeof bk) != 0)
                return message(a, "E320", 1, JK_S_E320, GNAME[g]);
            fixed++;
            add_name(list, sizeof list, "vcfast.asi");
        }
    }
    /* r17: JKIV's FusionFix laid on (backup + journal), unless the player chose USE MINE; the player's .cfg stays */
    if (!ff_mine_chosen(a, g)) {
        char ffl[200] = "";
        if ((r = ff_lay_on(a, g, ffl, sizeof ffl)) < 0) return message(a, "E320", 1, JK_S_E320, GNAME[g]);
        if (r) { fixed += r; add_name(list, sizeof list, ffl); }
    }
    {   /* r17: JKIV's ASI loader and XLivelessAddon, laid on like vcfast (the player's ini stays) */
        char put[120] = "";
        if ((r = put_loader(a, g, put, sizeof put)) < 0) return message(a, "E320", 1, JK_S_E320, GNAME[g]);
        if (r) { fixed += r; add_name(list, sizeof list, put); }
    }
    {   /* r14: mods that stop the game on PS4, copied in again */
        char names[300];
        int k = jkiv_app_set_aside(a, g, names, sizeof names);
        if (k < 0) return message(a, "E330", 1, JK_S_ASIDE_FAIL, GNAME[g], names);
        if (k > 0) { fixed += k; add_name(list, sizeof list, names); }
    }
    logf_(a, "repair %s: %d fixed %s", GKEY[g], fixed, list);
    if (fixed) message(a, JK_S_REP_HEAD, 0, JK_S_REP_FIXED, fixed, list);
    else message(a, JK_S_REP_HEAD, 0, "%s", JK_S_REP_ALL_OK);
    refresh(a);
    a->m.screen = JKS_MESSAGE;
    return fixed;
}

/* a tree without following links (a Wine prefix links dosdevices/z: to /) */
static void rm_tree(const char *p)
{
    struct stat st;
    if (lstat(p, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        DIR *dp = opendir(p);
        if (dp) {
            struct dirent *e;
            while ((e = readdir(dp))) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                char c[1200];
                if (pathf(c, sizeof c, "%s/%s", p, e->d_name) == 0) rm_tree(c);
            }
            closedir(dp);
        }
        (void)rmdir(p);
    } else {
        (void)unlink(p);
    }
}

/* FRESH WINE SETUP keeps one old prefix (the newest aside); older <g>.old-rebuild-* go */
static void prune_asides(JkivApp *a, int g, const char *keep)
{
    char dir[512], pre[64];
    pathf(dir, sizeof dir, "%s/prefixes", a->s->system_root);
    snprintf(pre, sizeof pre, "%s.old-rebuild-", GKEY[g]);
    const char *kb = strrchr(keep, '/');
    kb = kb ? kb + 1 : keep;
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (strncmp(e->d_name, pre, strlen(pre)) || !strcmp(e->d_name, kb)) continue;
        char p[700];
        if (pathf(p, sizeof p, "%s/%s", dir, e->d_name) != 0) continue;
        rm_tree(p);
        logf_(a, "fresh setup: old prefix %s removed", e->d_name);
    }
    closedir(dp);
}

int jkiv_app_rebuild_prefix(JkivApp *a, int g)
{
    char pd[512], aside[600] = "", stamp[40];
    prefix_dir(a, g, pd, sizeof pd);
    stamp_now(a, stamp, sizeof stamp);
    if (!a->eng_ok || a->m.g[g].exe.state != JKIV_EXE_OK || a->m.g[g].found != 1) return message(a, JK_S_REP_HEAD, 1, "%s", JK_S_REP_NO_GAME);
    if (jk_fs_exists(pd)) {
        int k;
        for (k = 1; k < 100; k++) {
            if (k == 1) pathf(aside, sizeof aside, "%s.old-rebuild-%s", pd, stamp);
            else pathf(aside, sizeof aside, "%s.old-rebuild-%s.%d", pd, stamp, k);
            if (!jk_fs_exists(aside)) break;
        }
        if (k == 100 || jk_fs_rename(pd, aside) != 0) return message(a, "E301", 1, "%s %s", JK_S_E301, JK_S_NOTHING_CHANGED);
        (void)utimes(aside, NULL);   /* the newest aside: the seed import copies the saves from it */
        logf_(a, "rebuild %s: old prefix -> %s", GKEY[g], aside);
        prune_asides(a, g, aside);   /* only the newest old prefix stays (and the saves come from it) */
    }
    char ip[512];
    game_state(a, g, "install.txt", ip, sizeof ip);
    JkivScreen back = a->m.screen;
    if (install_game(a, g) != 0) return -1;
    a->m.screen = back;
    refresh(a);
    const char *base = strrchr(aside, '/');
    message(a, JK_S_REP_HEAD, 0, JK_S_REP_REBUILT, GNAME[g], aside[0] ? (base ? base + 1 : aside) : "-");
    return 0;
}

/* ---- r14: mods that stop the game on PS4 ------------------------------------------------------------------
 * Exactly the plugins a full VC Nextgen / VCANGE pack carries that the proven console folder does not have
 * (evidence: the last working VC run loads only xlive.dll, d3d9.dll, binkw32.dll, vcfast.asi and plugins/{FusionFix,
 * IVTweaker, XLivelessAddon, ZolikaPatch}; the tester bundles 2026-12-12 load exactly these ten more). IVSDKDotNet.asi
 * needs .NET (Wine Mono, not on PS4: exit before the first frame); discord_rpc.asi pulls in the network DLLs that fault on
 * PS4; the rest were never run here. Exact places, any letter case: [0] the game folder, [1] its plugins/. */
/* r19: the old dsound.dll ASI loader (91,648 B, in every VC Nextgen zip; FusionFix warns and ASIs load twice beside JKIV's xlive.dll)
 * and IVLodLights.asi: both were set aside by hand on the bench 2026-12-17 (E501) but missed in r14 */
static const char *const SET_ASIDE_ROOT[] = { "IVSDKDotNet.asi", "dsound.dll", "IVLodLights.asi", NULL };
static const char *const SET_ASIDE_PLUGINS[] = {
    "discord_rpc.asi", "libssp-0.dll", "ZMenuIV.asi", "GTAIV.XboxRainDroplets.asi", "VolumetricLights.asi", "V-Handling.asi",
    "ScriptHook.dll", "ScriptHookHook.dll", "bass.dll", NULL };

static int aside_name(int where, const char *n)
{
    for (const char *const *s = where ? SET_ASIDE_PLUGINS : SET_ASIDE_ROOT; *s; s++) if (!strcasecmp(n, *s)) return 1;
    return 0;
}

static void aside_journal(const JkivApp *a, int g, char *out, size_t cap) { game_state(a, g, "set-aside.txt", out, cap); }

/* journal lines "aside\t<path in the game folder>\t<path under System>" whose set-aside copy still exists */
static int aside_count(const JkivApp *a, int g)
{
    char jp[512];
    aside_journal(a, g, jp, sizeof jp);
    size_t len = 0;
    char *t = jk_fs_read(jp, 1 << 20, &len);
    int n = 0;
    char *save = NULL;
    for (char *ln = t ? strtok_r(t, "\n", &save) : NULL; ln; ln = strtok_r(NULL, "\n", &save)) {
        char *t1 = strchr(ln, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL, p[1024];
        if (strncmp(ln, "aside\t", 6) || !t2) continue;
        if (pathf(p, sizeof p, "%s/%s", a->s->system_root, t2 + 1) == 0 && jk_fs_exists(p)) n++;
    }
    free(t);
    return n;
}

/* one file of the game folder (src, rel = its path in the folder) to System/backup/<g>/set-aside/, journaled; 1 moved, -1 not */
static int aside_move(JkivApp *a, int g, const char *src, const char *rel, const char *name, char *list, size_t cap)
{
    char bk[900], dst[1400], jp[512];
    aside_journal(a, g, jp, sizeof jp);
    /* a name set aside before (the player copied it in again) gets .2, .3, ...: nothing is overwritten */
    int k = 1;
    do {
        if (k == 1) snprintf(bk, sizeof bk, "backup/%s/set-aside/%s", GKEY[g], rel);
        else snprintf(bk, sizeof bk, "backup/%s/set-aside/%s.%d", GKEY[g], rel, k);
        if (pathf(dst, sizeof dst, "%s/%s", a->s->system_root, bk) != 0) return -1;
    } while (jk_fs_exists(dst) && ++k < 100);
    /* the journal line first (r21): a stop between the two leaves a line without a copy, which every reader skips; the
     * other way round the player's file would be aside with nothing to bring it back */
    size_t jl = 0;
    char *old = jk_fs_read(jp, 1 << 20, &jl);
    size_t need = jl + strlen(rel) + strlen(bk) + 16;
    char *nt = malloc(need);
    int ok = 0;
    if (nt) {
        snprintf(nt, need, "%saside\t%s\t%s\n", old ? old : "", rel, bk);
        ok = write_text(jp, nt) == 0;
        if (!ok) logf_(a, "set-aside %s: journal not written", GKEY[g]);
    }
    free(nt);
    if (ok && jk_fs_rename(src, dst) != 0 && (jk_fs_mkdir_parent(dst) != 0 || jk_fs_copy_checked(src, dst, NULL) != 0 || jk_fs_remove(src) != 0)) {
        ok = 0;
        if (old) (void)write_text(jp, old); else (void)jk_fs_remove(jp);
    }
    free(old);
    if (!ok) {
        logf_(a, "set-aside %s: %s could not be moved", GKEY[g], rel);
        if (list && cap) jkiv_cpy(list, cap, rel);
        return -1;
    }
    if (list && cap) add_name(list, cap, name);
    logf_(a, "set-aside %s: %s -> %s", GKEY[g], rel, bk);
    return 1;
}

int jkiv_app_set_aside(JkivApp *a, int g, char *list, size_t cap)
{
    JkivGameView *v = &a->m.g[g];
    if (list && cap) list[0] = 0;
    if (v->found != 1 || !v->dir[0]) return 0;
    char locs[2][1024], pre[2][256];
    int where[2], nl = 0;
    jkiv_cpy(locs[nl], sizeof locs[0], v->dir); pre[nl][0] = 0; where[nl++] = 0;
    if (ci_path(v->dir, "plugins", locs[nl], sizeof locs[0]) == 0 && jk_fs_is_dir(locs[nl])) {
        const char *b = strrchr(locs[nl], '/');
        snprintf(pre[nl], sizeof pre[0], "%s/", b ? b + 1 : "plugins");
        where[nl++] = 1;
    }
    int moved = 0;
    for (int l = 0; l < nl; l++) {
        char names[16][256];
        int nn = 0;
        DIR *dp = opendir(locs[l]);
        if (!dp) continue;
        struct dirent *e;
        while ((e = readdir(dp)) && nn < 16) if (aside_name(where[l], e->d_name)) jkiv_cpy(names[nn++], sizeof names[0], e->d_name);
        closedir(dp);
        for (int i = 0; i < nn; i++) {
            char src[1400], rel[600];
            struct stat st;
            if (pathf(src, sizeof src, "%s/%s", locs[l], names[i]) != 0 || lstat(src, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            snprintf(rel, sizeof rel, "%s%s", pre[l], names[i]);
            if (aside_move(a, g, src, rel, names[i], list, cap) < 0) return -1;
            moved++;
        }
    }
    /* review #6: another Ultimate ASI Loader under a proxy name the exe loads would load every ASI a second time beside
     * JKIV's xlive.dll: it goes aside too (only a UAL; any other DLL stays) */
    if (xlive_set_ok(a, g) && comp_ok(a, "asi_loader"))
        for (int k = 0; k < 8; k++) {
            char nm[64], src[1400];
            if (!jkiv_other_ual(v->dir, v->exe.ual_imports, nm, sizeof nm) || pathf(src, sizeof src, "%s/%s", v->dir, nm) != 0) break;
            if (aside_move(a, g, src, nm, nm, list, cap) < 0) return -1;
            moved++;
        }
    v->set_aside = aside_count(a, g);
    return moved;
}

int jkiv_app_restore_set_aside(JkivApp *a, int g)
{
    JkivGameView *v = &a->m.g[g];
    char jp[512];
    aside_journal(a, g, jp, sizeof jp);
    size_t len = 0;
    char *t = jk_fs_read(jp, 1 << 20, &len);
    if (!t || v->found != 1) { free(t); return 0; }
    char *keep = calloc(1, len + 1);
    size_t kl = 0;
    int n = 0;
    char *save = NULL;
    for (char *ln = strtok_r(t, "\n", &save); ln; ln = strtok_r(NULL, "\n", &save)) {
        char *t1 = strchr(ln, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL, from[1024], to[1400], rel[600];
        if (strncmp(ln, "aside\t", 6) || !t2 || (size_t)(t2 - t1 - 1) >= sizeof rel) continue;
        memcpy(rel, t1 + 1, (size_t)(t2 - t1 - 1)); rel[t2 - t1 - 1] = 0;
        if (pathf(from, sizeof from, "%s/%s", a->s->system_root, t2 + 1) != 0 || !jk_fs_exists(from)) continue;
        if (jk_fs_safe_path(v->dir, rel) != 0 || jk_fs_join(to, sizeof to, v->dir, rel) != 0) continue;
        if (!jk_fs_exists(to) && jk_fs_rename(from, to) == 0) { n++; logf_(a, "set-aside %s: %s put back", GKEY[g], rel); continue; }
        /* a file is there again (or the move failed): the set-aside copy stays, so does its line */
        if (keep) { memcpy(keep + kl, ln, strlen(ln)); kl += strlen(ln); keep[kl++] = '\n'; }
    }
    if (keep && kl) (void)write_text(jp, keep);
    else (void)jk_fs_remove(jp);
    free(keep); free(t);
    v->set_aside = aside_count(a, g);
    return n;
}

int jkiv_app_remove_changes(JkivApp *a, int g)
{
    JkivGameView *v = &a->m.g[g];
    int n = 0;
    char ip[512], dst[1024];
    game_state(a, g, "install.txt", ip, sizeof ip);
    size_t len = 0;
    char *rec = jk_fs_read(ip, 1 << 20, &len);
    /* vcfast.asi: back to what was there before JKIV's first change (the oldest journal line) */
    char *save = NULL;
    for (char *ln = rec ? strtok_r(rec, "\n", &save) : NULL; ln; ln = strtok_r(NULL, "\n", &save)) {
        char rel[64], before[80], after[80], bk[600];
        if (sscanf(ln, "journal %63s before %79s after %79s backup %599s", rel, before, after, bk) != 4 || strcmp(rel, "vcfast.asi")) continue;
        if (jk_fs_join(dst, sizeof dst, v->dir, rel) != 0) break;
        if (!strcmp(before, "none")) { if (jk_fs_exists(dst) && jk_fs_remove(dst) == 0) n++; }
        else if (strcmp(bk, "-")) {
            char from[1024];
            if (pathf(from, sizeof from, "%s/%s", a->s->system_root, bk) == 0 && jk_fs_copy_checked(from, dst, before) == 0) n++;
        }
        break;
    }
    /* r17: the files laid on by name (xlive.dll, XLivelessAddon.asi/.ini): per file, the oldest journal line says what
     * was there before JKIV. A player's file comes back from its backup (sha checked); a file that was not there goes,
     * while it is still one of JKIV's copies (a later change by the player stays) */
    save = NULL;
    free(rec);
    rec = jk_fs_read(ip, 1 << 20, &len);
    {
        enum { NR = 32 };
        static char rels[NR][64], first_before[NR][80], first_bk[NR][600], afters[NR][66 * 64];   /* review #16: room for 64 shas */
        int nr = 0;
        for (char *ln = rec ? strtok_r(rec, "\n", &save) : NULL; ln; ln = strtok_r(NULL, "\n", &save)) {
            char rel[64], before[80], after[80], bk[600];
            if (sscanf(ln, "journal %63s before %79s after %79s backup %599s", rel, before, after, bk) != 4 || !strcmp(rel, "vcfast.asi")) continue;
            int k = 0;
            while (k < nr && strcmp(rels[k], rel)) k++;
            if (k == nr) {
                if (nr == NR) continue;
                nr++;
                jkiv_cpy(rels[k], sizeof rels[k], rel);
                jkiv_cpy(first_before[k], sizeof first_before[k], before);
                jkiv_cpy(first_bk[k], sizeof first_bk[k], bk);
                afters[k][0] = 0;
            }
            size_t al = strlen(afters[k]);
            if (al + strlen(after) + 2 < sizeof afters[k]) snprintf(afters[k] + al, sizeof afters[k] - al, "%s ", after);
        }
        for (int k = 0; k < nr; k++) {
            char got[65];
            if (rels[k][0] && rels[k][strlen(rels[k]) - 1] == '/') continue;   /* a folder: after the files */
            if (jk_fs_safe_path(v->dir, rels[k]) != 0 || jk_fs_join(dst, sizeof dst, v->dir, rels[k]) != 0) continue;
            int ours = jk_fs_exists(dst) && jk_fs_sha256(dst, got, NULL) == 0 && strstr(afters[k], got);
            if (!strcmp(first_before[k], "none")) {
                if (ours && jk_fs_remove(dst) == 0) { n++; logf_(a, "remove %s: JKIV's %s taken out", GKEY[g], rels[k]); }
            } else if (strcmp(first_bk[k], "-") && (ours || !jk_fs_exists(dst))) {
                char from[1024];
                if (pathf(from, sizeof from, "%s/%s", a->s->system_root, first_bk[k]) == 0 && jk_fs_copy_checked(from, dst, first_before[k]) == 0) {
                    n++;
                    logf_(a, "remove %s: the player's %s put back", GKEY[g], rels[k]);
                }
            }
        }
        /* review #16: a folder JKIV made (journal "<dir>/ ... after dir") goes when it is empty again */
        for (int k = 0; k < nr; k++) {
            char dp[1024], d0[64];
            size_t rl = strlen(rels[k]);
            if (!rl || rels[k][rl - 1] != '/' || strcmp(first_before[k], "none")) continue;
            jkiv_cpy(d0, sizeof d0, rels[k]);
            d0[rl - 1] = 0;
            char probe[128];
            snprintf(probe, sizeof probe, "%s/.jkiv-probe", d0);   /* safe_path wants a file at the end: a dir, no link */
            if (jk_fs_safe_path(v->dir, probe) == 0 && jk_fs_join(dp, sizeof dp, v->dir, d0) == 0 && rmdir(dp) == 0) {
                n++;
                logf_(a, "remove %s: empty %s removed", GKEY[g], d0);
            }
        }
    }
    free(rec);
    rec = jk_fs_read(ip, 1 << 20, &len);
    if (!n && !rec && v->exe.state == JKIV_EXE_OK && pathf(dst, sizeof dst, "%s/vcfast.asi", v->dir) == 0 && jk_fs_exists(dst)) {
        /* no record: only a vcfast.asi that is one of the package's own goes */
        char got[65], src[512], vsha[65];
        if (jk_fs_sha256(dst, got, NULL) == 0)
            for (const char *const *nm = (const char *const[]){ "vcfast.vc", "vcfast.iv", NULL }; *nm; nm++)
                if (jkiv_engine_component(&a->eng, *nm, src, sizeof src, vsha) == 0 && !strcmp(vsha, got) && jk_fs_remove(dst) == 0) { n++; break; }
    }
    free(rec);
    (void)jk_fs_remove(ip);
    /* the FusionFix settings JKIV edits at PLAY (ff_cfg_keys): the player's cfg back, the backup gone (a later PLAY
     * backs up the cfg again before it edits it) */
    static const char *const CFG[] = { "plugins/GTAIV.EFLC.FusionFix.cfg", "GTAIV.EFLC.FusionFix.cfg", NULL };
    for (const char *const *at = CFG; *at; at++) {
        char b[1024], real[1024];
        if (pathf(b, sizeof b, "%s/backup/%s/fusionfix-cfg/%s", a->s->system_root, GKEY[g], *at) != 0 || !jk_fs_exists(b)) continue;
        if (ci_path(v->dir, *at, real, sizeof real) != 0 && jk_fs_join(real, sizeof real, v->dir, *at) != 0) continue;
        if (jk_fs_mkdir_parent(real) == 0 && jk_fs_copy_checked(b, real, NULL) == 0) {
            (void)jk_fs_remove(b);
            logf_(a, "remove %s: FusionFix settings %s restored", GKEY[g], *at);
            n++;
        }
    }
    n += zolika_undo(a, g);
    /* JKIV's FusionFix: the player's own files back (USE MINE) */
    char ffj[512];
    game_state(a, g, "fusionfix.txt", ffj, sizeof ffj);
    if (jk_fs_exists(ffj)) { (void)ff_use_mine(a, g); n++; }
    /* r14: the mods JKIV set aside go back */
    n += jkiv_app_restore_set_aside(a, g);
    logf_(a, "remove %s: %d changes taken out", GKEY[g], n);
    refresh(a);
    if (n) message(a, JK_S_REP_HEAD, 0, JK_S_REP_REMOVED, GNAME[g], n);
    else message(a, JK_S_REP_HEAD, 0, JK_S_REP_NOTHING, GNAME[g]);
    return n;
}

/* dir/rel with every part matched in any letter case; 0 = found (out = the real path) */
static int ci_path(const char *dir, const char *rel, char *out, size_t cap)
{
    char cur[1024], part[256];
    jkiv_cpy(cur, sizeof cur, dir);
    for (const char *r = rel; *r;) {
        size_t n = strcspn(r, "/");
        if (n == 0 || n >= sizeof part) return -1;
        memcpy(part, r, n); part[n] = 0;
        DIR *dp = opendir(cur);
        if (!dp) return -1;
        struct dirent *e;
        int found = 0;
        while ((e = readdir(dp))) if (!strcasecmp(e->d_name, part)) { found = 1; break; }
        if (found && pathf(cur + strlen(cur), sizeof cur - strlen(cur), "/%s", e->d_name) != 0) found = 0;
        closedir(dp);
        if (!found) return -1;
        r += n;
        if (*r == '/') r++;
    }
    jkiv_cpy(out, cap, cur);
    return 0;
}

/* one "Key = value" line edit; 1 = the line is that key (fresh written to out) */
static int key_line(const char *line, size_t ll, const char *key, const char *val, char *out, size_t *ol, int *changed)
{
    const char *k = line;
    size_t kl = strlen(key);
    while (k < line + ll && (*k == ' ' || *k == '\t')) k++;
    if ((size_t)(line + ll - k) < kl || strncasecmp(k, key, kl)) return 0;
    const char *t = k + kl;
    while (t < line + ll && (*t == ' ' || *t == '\t')) t++;
    if (t >= line + ll || *t != '=') return 0;
    int cr = ll && line[ll - 1] == '\r';
    char fresh[96];
    int fl = snprintf(fresh, sizeof fresh, "%s = %s%s", key, val, cr ? "\r" : "");
    if ((size_t)fl != ll || memcmp(fresh, line, ll)) *changed = 1;
    memcpy(out + *ol, fresh, (size_t)fl);
    *ol += (size_t)fl;
    return 1;
}

/* line edits only: every line naming key k1 (or k2) gets its value; the file as it was is kept in backup once.
 * 1 written, 0 nothing to change, -1 not read or not written */
static int keys_edit(const char *file, const char *k1, const char *v1, const char *k2, const char *v2, const char *backup)
{
    size_t len = 0;
    char *d = jk_fs_read(file, 4u << 20, &len);
    if (!d) return -1;
    char *out = malloc(len * 2 + 128);
    if (!out) { free(d); return -1; }
    size_t ol = 0;
    int changed = 0, rc = 0;
    for (size_t pos = 0; pos < len;) {
        char *nl = memchr(d + pos, '\n', len - pos);
        size_t ll = nl ? (size_t)(nl - (d + pos)) : len - pos;
        const char *line = d + pos;
        if (!key_line(line, ll, k1, v1, out, &ol, &changed) && !(k2 && key_line(line, ll, k2, v2, out, &ol, &changed))) {
            memcpy(out + ol, line, ll);
            ol += ll;
        }
        if (nl) out[ol++] = '\n';
        pos += ll + (nl ? 1 : 0);
    }
    if (changed) {
        if (!jk_fs_exists(backup)) { (void)jk_fs_mkdir_parent(backup); (void)jk_fs_copy_checked(file, backup, NULL); }
        rc = jk_fs_write_atomic(file, out, ol) == 0 ? 1 : -1;
    }
    free(out);
    free(d);
    return rc;
}

/* the FusionFix keys JKIV sets at PLAY (design 7), in every FusionFix cfg of the game folder (plugins/ or the
 * folder itself, any letter case): FpsLimitPreset = 2 (Off: the frame rate is JKIV's, a leftover limiter would
 * break a real 60) and GraphicsAPI = 0 (DirectX 9, so FusionFix's d3d9 switch loads our client). Line edits only. */
static void ff_cfg_keys(JkivApp *a, int g)
{
    static const char *const AT[] = { "plugins/GTAIV.EFLC.FusionFix.cfg", "GTAIV.EFLC.FusionFix.cfg", NULL };
    for (const char *const *at = AT; *at; at++) {
        char cfg[1024], b[1024];
        if (ci_path(a->m.g[g].dir, *at, cfg, sizeof cfg) != 0 || pathf(b, sizeof b, "%s/backup/%s/fusionfix-cfg/%s", a->s->system_root, GKEY[g], *at) != 0) continue;
        if (keys_edit(cfg, "FpsLimitPreset", "2", "GraphicsAPI", "0", b) == 1) logf_(a, "fusionfix cfg %s: FpsLimitPreset = 2, GraphicsAPI = 0 (%s)", *at, GKEY[g]);
    }
}

/* ---- ZolikaPatch.ini: single values changed at PLAY, each put back at REMOVE ------------------------------- */

/* the value of a "Key=1" / "Key = 1" line (any letter case): 1 = this line sets key; at and vl = where its value is */
static int ini_line_value(const char *line, size_t ll, const char *key, size_t *at, size_t *vl)
{
    size_t kl = strlen(key), i = 0;
    while (i < ll && (line[i] == ' ' || line[i] == '\t')) i++;
    if (ll - i < kl || strncasecmp(line + i, key, kl)) return 0;
    i += kl;
    while (i < ll && (line[i] == ' ' || line[i] == '\t')) i++;
    if (i >= ll || line[i] != '=') return 0;
    i++;
    while (i < ll && (line[i] == ' ' || line[i] == '\t')) i++;
    *at = i;
    while (i < ll && !strchr(" \t\r;", line[i])) i++;
    *vl = i - *at;
    return 1;
}

/* the value of key in the text (the first line that sets it); 0 found, -1 no such line (or a value too long to keep) */
static int ini_text_value(const char *d, size_t len, const char *key, char *out, size_t cap)
{
    for (size_t pos = 0; pos < len;) {
        const char *nl = memchr(d + pos, '\n', len - pos);
        size_t ll = nl ? (size_t)(nl - (d + pos)) : len - pos, at, vl;
        if (ini_line_value(d + pos, ll, key, &at, &vl)) {
            if (vl >= cap) return -1;
            memcpy(out, d + pos + at, vl);
            out[vl] = 0;
            return 0;
        }
        pos += ll + 1;
    }
    return -1;
}

/* every line that sets key to from gets the value to; spelling, spaces and every other byte stay. malloc'd text or NULL */
static char *ini_text_set(const char *d, size_t len, const char *key, const char *from, const char *to, size_t *outlen)
{
    size_t lines = 1, tl = strlen(to), fl = strlen(from), ol = 0;
    for (size_t i = 0; i < len; i++) lines += d[i] == '\n';
    char *out = malloc(len + lines * tl + 1);
    if (!out) return NULL;
    for (size_t pos = 0; pos < len;) {
        const char *line = d + pos, *nl = memchr(line, '\n', len - pos);
        size_t ll = nl ? (size_t)(nl - line) : len - pos, at, vl, whole = ll + (nl ? 1 : 0);
        if (ini_line_value(line, ll, key, &at, &vl) && vl == fl && !memcmp(line + at, from, fl)) {
            memcpy(out + ol, line, at); ol += at;
            memcpy(out + ol, to, tl); ol += tl;
            memcpy(out + ol, line + at + vl, whole - at - vl); ol += whole - at - vl;
        } else {
            memcpy(out + ol, line, whole); ol += whole;
        }
        pos += whole;
    }
    *outlen = ol;
    return out;
}

static int zolika_files(const JkivApp *a, int g, const char *at, char *b, char *rec, size_t cap)
{
    return pathf(b, cap, "%s/backup/%s/zolika-ini/%s", a->s->system_root, GKEY[g], at) != 0
        || pathf(rec, cap, "%s/backup/%s/zolika-ini/%s.values", a->s->system_root, GKEY[g], at) != 0 ? -1 : 0;
}

/* one value of the ini to 0. The player's own value goes into <backup>.values ("Key=value", one line per key) first: no
 * record, no edit. r20 kept a copy of the whole file instead, made before it changed BikeFeetFix: from there comes that
 * one value only (the player may have changed the others since). 1 set, 0 nothing to do (key not there, or 0), -1 failed */
static int zolika_zero(const char *ini, const char *key, const char *b, const char *rec)
{
    char val[64], old[64], rv[64], text[256] = "";
    size_t len = 0, rl = 0, bl = 0, ol = 0;
    char *d = jk_fs_read(ini, 4u << 20, &len);
    if (!d) return -1;
    if (ini_text_value(d, len, key, val, sizeof val) != 0 || !strcmp(val, "0")) { free(d); return 0; }
    static const char *const KEYS[] = { "BikeFeetFix", "NoPhysicsSleep", NULL };
    char *r = jk_fs_read(rec, 4096, &rl), *w = r ? NULL : jk_fs_read(b, 4u << 20, &bl);
    for (const char *const *k = KEYS; *k; k++) {
        const char *keep = NULL;
        if (!strcmp(*k, key)) keep = val;   /* also when recorded before: the player set it again since */
        else if (r && ini_text_value(r, rl, *k, rv, sizeof rv) == 0) keep = rv;
        else if (w && !strcmp(*k, "BikeFeetFix") && ini_text_value(w, bl, *k, old, sizeof old) == 0) keep = old;
        if (keep) snprintf(text + strlen(text), sizeof text - strlen(text), "%s=%s\n", *k, keep);
    }
    free(r); free(w);
    int rc = -1;
    if (write_text(rec, text) == 0) {
        if (!jk_fs_exists(b)) (void)jk_fs_copy_checked(ini, b, NULL);
        char *out = ini_text_set(d, len, key, val, "0", &ol);
        if (out && jk_fs_write_atomic(ini, out, ol) == 0) rc = 1;
        free(out);
    }
    free(d);
    return rc;
}

/* PLAY. BikeFeetFix (r20): ZolikaPatch and FusionFix patch the same instruction of the game (0xBCB92B, feet on a standing
 * bike). FusionFix looks for the game's own bytes there on a worker thread; when ZolikaPatch was first it finds none and
 * the game dies about a second into its start (fault in FusionFix, RVA 0x6CB1B). So with FusionFix in the folder it goes
 * to 0: FusionFix makes the same fix.
 * NoPhysicsSleep (r21), Vice City only: the pack ships 1, wrecks and debris then never come to rest and keep costing time
 * after a fight; 0 is the game's own rule. GTA IV's folder is not touched: the game does not load ZolikaPatch there. */
static void zolika_keys(JkivApp *a, int g)
{
    const char *dir = a->m.g[g].dir;
    int ff = has_ci(dir, "plugins/GTAIV.EFLC.FusionFix.asi") || has_ci(dir, "GTAIV.EFLC.FusionFix.asi");
    for (const char *const *at = ZP_INI; *at; at++) {
        char ini[1024], b[1024], rec[1024];
        int r;
        if (ci_path(dir, *at, ini, sizeof ini) != 0 || zolika_files(a, g, *at, b, rec, sizeof b) != 0) continue;
        if (ff && (r = zolika_zero(ini, "BikeFeetFix", b, rec)))
            logf_(a, "zolikapatch %s: BikeFeetFix = 0 %s (%s: FusionFix makes the same fix)", *at, r > 0 ? "set" : "NOT set", GKEY[g]);
        if (g == JKIV_VC && (r = zolika_zero(ini, "NoPhysicsSleep", b, rec)))
            logf_(a, "zolikapatch %s: NoPhysicsSleep = 0 %s (%s: the game's own rule)", *at, r > 0 ? "set" : "NOT set", GKEY[g]);
    }
}

/* REMOVE: every value JKIV set to 0 gets the player's own value again; a value the player changed since stays, and so
 * does the rest of the ini. The record goes when the ini is written (or gone). Returns how many files were changed */
static int zolika_undo(JkivApp *a, int g)
{
    static const char *const KEYS[] = { "BikeFeetFix", "NoPhysicsSleep", NULL };
    int n = 0;
    for (const char *const *at = ZP_INI; *at; at++) {
        char ini[1024], b[1024], rec[1024], val[64], now[64];
        if (zolika_files(a, g, *at, b, rec, sizeof b) != 0 || (!jk_fs_exists(b) && !jk_fs_exists(rec))) continue;
        int have = jk_fs_exists(rec), changed = 0, ok = 1;
        size_t rl = 0, len = 0, ol = 0;
        char *r = jk_fs_read(have ? rec : b, 4u << 20, &rl), *d = NULL;
        if (ci_path(a->m.g[g].dir, *at, ini, sizeof ini) == 0) {
            d = jk_fs_read(ini, 4u << 20, &len);
            ok = r && d;
            for (const char *const *k = KEYS; ok && *k; k++) {
                if (!have && strcmp(*k, "BikeFeetFix")) continue;   /* r20's whole-file copy: the one key r20 changed */
                if (ini_text_value(r, rl, *k, val, sizeof val) != 0 || !strcmp(val, "0")) continue;
                if (ini_text_value(d, len, *k, now, sizeof now) != 0 || strcmp(now, "0")) continue;
                char *out = ini_text_set(d, len, *k, "0", val, &ol);
                if (!out) { ok = 0; break; }
                free(d); d = out; len = ol; changed = 1;
                logf_(a, "remove %s: %s %s = %s again", GKEY[g], *at, *k, val);
            }
            if (ok && changed && jk_fs_write_atomic(ini, d, len) != 0) ok = 0;
        }
        free(r); free(d);
        if (!ok) { logf_(a, "remove %s: %s not written, its record stays", GKEY[g], *at); continue; }
        n += changed;
        (void)jk_fs_remove(rec);
        (void)jk_fs_remove(b);
    }
    return n;
}

/* r11 (owner): warm caches ship in the PKG (jkiv-files/cache/<g>/<name>.dxvk-cache, jkiv-files/cache/radv/<tree>).
 * The DXVK state cache goes into cacheto (where the server reads and writes it) when the player's file is missing;
 * otherwise the shipped entries the player lacks are added and the player's own are kept. Size says nothing about
 * content: a bigger player cache can still miss the shipped effects, and each one it misses stops a frame for the
 * time of a shader compile. */
static void seed_cache(JkivApp *a, const JkivCompose *c, int g)
{
    char from[600];
    if (!c->cacheto[0] || pathf(from, sizeof from, "%s/cache/%s", a->s->files_dir, GKEY[g]) != 0 || !jk_fs_is_dir(from)) return;
    DIR *dp = opendir(from);
    if (!dp) return;
    struct dirent *e;
    while ((e = readdir(dp))) {
        size_t n = strlen(e->d_name);
        if (n < 12 || strcmp(e->d_name + n - 11, ".dxvk-cache")) continue;
        char src[1024], dst[1024];
        if (pathf(src, sizeof src, "%s/%s", from, e->d_name) != 0 || pathf(dst, sizeof dst, "%s/%s", c->cacheto, e->d_name) != 0) continue;
        long long have = jk_fs_exists(dst) ? jk_fs_size(dst) : -1, ship = jk_fs_size(src);
        if (have > 0) {
            enum { CACHE_MAX = 16 << 20 };
            size_t sn = 0, on = 0, un = 0;
            int added = 0;
            unsigned char *sb = (unsigned char *)jk_fs_read(src, CACHE_MAX, &sn), *ob = (unsigned char *)jk_fs_read(dst, CACHE_MAX, &on);
            unsigned char *ub = sb && ob ? jk_dxcache_union(sb, sn, ob, on, &un, &added) : NULL;
            int rc = ub && added ? jk_fs_write_atomic(dst, ub, un) : 0, merged = ub != NULL;
            free(sb); free(ob); free(ub);
            if (merged) {
                if (added) logf_(a, "state cache %s: %s, %d shipped pipelines (%lld -> %zu bytes)", rc ? "not merged" : "merged", dst, added, have, un);
                continue;
            }
        }
        if (have >= ship) continue; /* not a cache this launcher can read: as before */
        if (jk_fs_mkdir_parent(dst) == 0 && jk_fs_copy_checked(src, dst, NULL) == 0)
            logf_(a, "state cache warmed: %s (%lld -> %lld bytes)", dst, have, ship);
        else
            logf_(a, "state cache not warmed: %s", e->d_name);
    }
    closedir(dp);
}

/* the shipped RADV shader cache tree: only files the player does not have yet (MESA_SHADER_CACHE_DIR is
 * System/cache/radv; the driver gets the folder from radvg.env, engine.ini radv line) */
static int radv_fill(JkivApp *a, const char *from, const char *to, int depth)
{
    if (depth > 8) return 0;
    DIR *dp = opendir(from);
    if (!dp) return 0;
    int copied = 0;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (e->d_name[0] == '.' && (!e->d_name[1] || (e->d_name[1] == '.' && !e->d_name[2]))) continue;
        char src[1024], dst[1024];
        if (pathf(src, sizeof src, "%s/%s", from, e->d_name) != 0 || pathf(dst, sizeof dst, "%s/%s", to, e->d_name) != 0) continue;
        if (jk_fs_is_dir(src)) { copied += radv_fill(a, src, dst, depth + 1); continue; }
        if (jk_fs_exists(dst)) continue;
        if (jk_fs_mkdir_parent(dst) == 0 && jk_fs_copy_checked(src, dst, NULL) == 0) copied++;
    }
    closedir(dp);
    return copied;
}

static void seed_radv(JkivApp *a)
{
    char from[600], to[600];
    if (pathf(from, sizeof from, "%s/cache/radv", a->s->files_dir) != 0 || !jk_fs_is_dir(from)) return;
    if (pathf(to, sizeof to, "%s/cache/radv", a->s->system_root) != 0) return;
    int n = radv_fill(a, from, to, 0);
    if (n) logf_(a, "radv cache warmed: %d files", n);
}

/* ---- PLAY (design 5.3) ------------------------------------------------------------------ */

static int exe_name(const char *dir, char *out, size_t cap)
{
    DIR *dp = opendir(dir);
    if (!dp) return -1;
    struct dirent *e;
    int rc = -1;
    while ((e = readdir(dp)))
        if (!strcasecmp(e->d_name, "GTAIV.exe")) { jkiv_cpy(out, cap, e->d_name); rc = 0; break; }
    closedir(dp);
    return rc;
}

/* ---- your own saves (r12) ----------------------------------------------------------------- */

static int is_save(const char *n) { return !strncasecmp(n, "SGTA", 4); }

/* the folder (under dir) holding the newest SGTA* file */
static void newest_save(const char *dir, int depth, time_t *best, char *out, size_t cap)
{
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[1024];
        struct stat st;
        if (pathf(p, sizeof p, "%s/%s", dir, e->d_name) != 0 || lstat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode) && depth < 8) newest_save(p, depth + 1, best, out, cap);
        else if (S_ISREG(st.st_mode) && is_save(e->d_name) && st.st_mtime > *best) { *best = st.st_mtime; jkiv_cpy(out, cap, dir); }
    }
    closedir(dp);
}

/* key = value from an ini (any letter case, quotes and spaces dropped); 0 found */
static int ini_value(const char *path, const char *key, char *out, size_t cap)
{
    size_t len = 0;
    char *t = jk_fs_read(path, 1 << 16, &len);
    if (!t) return -1;
    int rc = -1;
    size_t kl = strlen(key);
    char *end = t + len;
    for (char *ln = t; ln < end && rc;) {
        char *nl = memchr(ln, '\n', (size_t)(end - ln));
        char *le = nl ? nl : end;
        *le = 0;                                       /* empty lines and blanks are skipped, not the end */
        while (*ln == ' ' || *ln == '\t' || *ln == '\r') ln++;
        if (*ln && !strncasecmp(ln, key, kl)) {
            char *v = ln + kl;
            while (*v == ' ' || *v == '\t') v++;
            if (*v == '=') {
                v++;
                while (*v == ' ' || *v == '\t' || *v == '"') v++;
                size_t n = strcspn(v, "\"\r;");
                while (n && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
                if (n < cap) { memcpy(out, v, n); out[n] = 0; rc = 0; }
            }
        }
        ln = le + 1;
    }
    free(t);
    return rc;
}

/* where the game keeps its saves: the folder with the newest save among the prefix's users and the game-folder save
 * paths of XLivelessAddon (CustomSavePath) and ZolikaPatch (LocalSettingsPath = 1 -> saves) */
static int save_dir(JkivApp *a, int g, char *out, size_t cap)
{
    const JkivGameView *v = &a->m.g[g];
    time_t best = -1;
    out[0] = 0;
    char p[1024], ini[1024], val[256];
    /* r17: with XLivelessAddon in the folder (the player's or JKIV's) and its ini naming a CustomSavePath, the game keeps
     * its saves only there (flat, as on the console: VC/Profiles/SGTA...). Imports go there even before the first save
     * (the folder is made), or next to the newest save already inside it. Without the addon: as before. */
    if (v->exe.state == JKIV_EXE_OK && jkiv_has_xliveless(v->dir)) {
        static const char *const XLI[] = { "plugins/XLivelessAddon.ini", "XLivelessAddon.ini", NULL };
        for (const char *const *x = XLI; *x; x++)
            if (ci_path(v->dir, *x, ini, sizeof ini) == 0 && ini_value(ini, "CustomSavePath", val, sizeof val) == 0 && val[0]
                && !strchr(val, ':') && !strstr(val, "..") && val[0] != '/' && val[0] != '\\') {
                for (char *c = val; *c; c++) if (*c == '\\') *c = '/';
                char xp[1024];
                if (ci_path(v->dir, val, xp, sizeof xp) != 0 && pathf(xp, sizeof xp, "%s/%s", v->dir, val) != 0) continue;
                newest_save(xp, 0, &best, out, cap);
                if (!out[0]) jkiv_cpy(out, cap, xp);
                return 0;
            }
    }
    prefix_dir(a, g, p, sizeof p);
    if (pathf(ini, sizeof ini, "%s/drive_c/users", p) == 0) newest_save(ini, 0, &best, out, cap);
    if (v->exe.state == JKIV_EXE_OK) {
        static const char *const XL[] = { "plugins/XLivelessAddon.ini", "XLivelessAddon.ini", NULL };
        for (const char *const *x = XL; *x; x++)
            if (ci_path(v->dir, *x, ini, sizeof ini) == 0 && ini_value(ini, "CustomSavePath", val, sizeof val) == 0 && val[0]
                && !strchr(val, ':') && !strstr(val, "..") && val[0] != '/' && val[0] != '\\') {
                for (char *c = val; *c; c++) if (*c == '\\') *c = '/';
                if (pathf(p, sizeof p, "%s/%s", v->dir, val) == 0) newest_save(p, 0, &best, out, cap);
            }
        for (const char *const *z = ZP_INI; *z; z++)
            if (ci_path(v->dir, *z, ini, sizeof ini) == 0 && ini_value(ini, "LocalSettingsPath", val, sizeof val) == 0 && !strcmp(val, "1")
                && pathf(p, sizeof p, "%s/saves", v->dir) == 0)
                newest_save(p, 0, &best, out, cap);
    }
    return out[0] ? 0 : -1;
}

static int import_walk(JkivApp *a, int g, const char *dir, int depth, const char *dst, const char *stamp, int *n)
{
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    struct dirent *e;
    int rc = 0;
    while (rc == 0 && (e = readdir(dp))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char s[1024], d[1024], have[65], got[65];
        struct stat st;
        if (pathf(s, sizeof s, "%s/%s", dir, e->d_name) != 0 || lstat(s, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 4) rc = import_walk(a, g, s, depth + 1, dst, stamp, n); continue; }
        if (!S_ISREG(st.st_mode) || !is_save(e->d_name)) continue;
        if (pathf(d, sizeof d, "%s/%s", dst, e->d_name) != 0 || jk_fs_sha256(s, got, NULL) != 0) { rc = -1; break; }
        if (jk_fs_exists(d) && jk_fs_sha256(d, have, NULL) == 0 && strcmp(have, got)) {
            char b[1024], bk[600], rel[300];
            snprintf(rel, sizeof rel, "saves/%s", e->d_name);
            if (backup_path(a, g, stamp, rel, b, sizeof b, bk, sizeof bk) != 0 || jk_fs_mkdir_parent(b) != 0 || jk_fs_copy_checked(d, b, have) != 0) { rc = -1; break; }
            logf_(a, "save backup %s -> %s", e->d_name, bk);
        }
        if (jk_fs_copy_checked(s, d, got) != 0 || jk_fs_remove(s) != 0) { rc = -1; break; }
        logf_(a, "save imported %s", e->d_name);
        (*n)++;
    }
    closedir(dp);
    return rc;
}

static int count_saves(const char *dir, int depth)
{
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    struct dirent *e;
    int n = 0;
    while ((e = readdir(dp))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[1024];
        struct stat st;
        if (pathf(p, sizeof p, "%s/%s", dir, e->d_name) != 0 || lstat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode) && depth < 4) n += count_saves(p, depth + 1);
        else if (S_ISREG(st.st_mode) && is_save(e->d_name)) n++;
    }
    closedir(dp);
    return n;
}

int jkiv_app_import_saves(JkivApp *a, int g)
{
    char in[600], dst[1024], stamp[40];
    if (pathf(in, sizeof in, "%s/Import/%s", a->s->product_root, GLEAF[g]) != 0 || count_saves(in, 0) == 0) return 0;
    if (save_dir(a, g, dst, sizeof dst) != 0) { logf_(a, "import %s: saves waiting, no save folder yet", GKEY[g]); return -2; }
    if (!jk_fs_is_dir(dst) && jk_fs_mkdir_p(dst) != 0) { message(a, JK_S_SAVES_HEAD, 1, JK_S_IMPORT_FAIL, GKEY[g]); return -1; }   /* r17: an empty CustomSavePath */
    stamp_now(a, stamp, sizeof stamp);
    int n = 0;
    if (import_walk(a, g, in, 0, dst, stamp, &n) != 0) { message(a, JK_S_SAVES_HEAD, 1, JK_S_IMPORT_FAIL, GKEY[g]); return -1; }
    size_t pl = strlen(a->s->product_root);
    const char *shown = !strncmp(dst, a->s->product_root, pl) && dst[pl] == '/' ? dst + pl + 1 : dst;
    logf_(a, "import %s: %d saves -> %s", GKEY[g], n, dst);
    if (n == 1) message(a, JK_S_SAVES_HEAD, 0, JK_S_IMPORTED_1, shown);
    else message(a, JK_S_SAVES_HEAD, 0, JK_S_IMPORTED, n, shown);
    return n;
}

/* GTAIV.exe one folder too deep (GTAIV/<name>/GTAIV.exe): 1 and the folder's name */
static int nested_game(const char *dir, char *name, size_t cap)
{
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    struct dirent *e;
    int hit = 0;
    while (!hit && (e = readdir(dp))) {
        char p[1300];
        if (e->d_name[0] == '.' || strlen(e->d_name) >= cap || pathf(p, sizeof p, "%s/%s", dir, e->d_name) != 0 || !jk_fs_is_dir(p)) continue;
        if ((hit = has_ci(p, "GTAIV.exe"))) jkiv_cpy(name, cap, e->d_name);
    }
    closedir(dp);
    return hit;
}

/* r21: a registry file that a power cut or a kernel panic destroyed stops every later start. The seed's copy goes in, the
 * damaged one is kept in System/backup/<g>/registry/. Healthy files are only read. Files repaired (names to list), -1 failed. */
static int repair_registry(JkivApp *a, int g, const char *pd, char *names, size_t ncap)
{
    static const char *const REGF[] = { "system.reg", "user.reg", "userdef.reg" };
    char sd[512];
    int n = 0;
    names[0] = 0;
    seed_dir(a, sd, sizeof sd);
    for (size_t i = 0; i < sizeof REGF / sizeof REGF[0]; i++) {
        int st = jk_seed_reg_state(sd, pd, REGF[i]);
        if (st < 0) logf_(a, "registry %s: %s could not be checked, left as it is", GKEY[g], REGF[i]);
        if (st != 0) continue;
        char kept[600], why[300] = "";
        int k = 1;
        do {
            if (pathf(kept, sizeof kept, "%s/backup/%s/registry/%s.damaged-%d", a->s->system_root, GKEY[g], REGF[i], k) != 0) return -1;
        } while (jk_fs_exists(kept) && ++k < 1000);
        if (jk_seed_restore(sd, a->s->app_roots, a->s->napp_roots, pd, REGF[i], kept, why, sizeof why) != 0) {
            logf_(a, "registry %s: %s", GKEY[g], why);
            jkiv_cpy(names, ncap, REGF[i]);
            return -1;
        }
        logf_(a, "registry %s: %s was damaged or missing; the seed's copy put in (old: %s)", GKEY[g], REGF[i], jk_fs_exists(kept) ? kept : "none");
        size_t l = strlen(names);
        snprintf(names + l, ncap - l, "%s%s", l ? ", " : "", REGF[i]);
        n++;
    }
    return n;
}

int jkiv_app_prepare_play(JkivApp *a, int g, char *why, size_t cap)
{
    JkivGameView *v = &a->m.g[g];
    if (!a->eng_ok) { jkiv_cpy(why, cap, a->eng_why); logf_(a, "engine set: %s", a->eng_why); return message(a, "E402", 1, "%s", JK_S_E402); }
    scan_game(a, g);   /* r21: the folder as it is now, not as it was when JKIV opened (files may have come by FTP since) */
    if (v->found == -1) return message(a, "E205", 1, JK_S_E205, v->dir, v->other);
    char deep[300];
    if (v->exe.state == JKIV_EXE_NONE && nested_game(v->dir, deep, sizeof deep)) return message(a, "E201", 1, JK_S_E201_DEEP, deep, GLEAF[g]);
    if (v->exe.state == JKIV_EXE_NONE) return message(a, "E201", 1, "%s", g == JKIV_GTAIV ? JK_S_E201 : JK_S_E201_VC);
    if (v->exe.state == JKIV_EXE_BAD) return message(a, "E203", 1, "%s", JK_S_E203);
    /* r17 (owner, restated): JKIV is made for GTA IV 1.0.8.0, but no version is ever refused: the Complete Edition and
     * every other version start with the general patches; the home screen and GAME FOLDER say so (JK_S_NOTE_VERSION) */
    /* r17: 1.0.8.0 cannot start without XLivelessAddon (JKIV does not ship it): refused before anything is written */
    if (g == JKIV_GTAIV && v->iv_req) return message(a, "E211", 1, "%s", JK_S_E211);
    if (g == JKIV_VC && v->req_missing) {
        const char *what = v->req_missing & JKIV_REQ_EXE ? JK_S_REQ_EXE : v->req_missing & JKIV_REQ_LOADER ? JK_S_REQ_LOADER : JK_S_REQ_UPDATE;
        return message(a, "E210", 1, JK_S_E210, what);
    }
    {   /* r14: mods that stop the game on PS4 leave the game folder first; say once which, then the next PLAY starts */
        char names[300];
        int k = jkiv_app_set_aside(a, g, names, sizeof names);
        if (k < 0) return message(a, "E330", 1, JK_S_ASIDE_FAIL, GNAME[g], names);
        if (k > 0) return message(a, JK_S_ASIDE_HEAD, 0, JK_S_ASIDE_MSG, k, k == 1 ? "" : "s", names, GKEY[g]);
    }
    if (v->installed != JKIV_INST_OK) {
        if (install_game(a, g) != 0) return -1;
        scan_game(a, g);
        if (v->installed != JKIV_INST_OK) return message(a, "E310", 1, "%s", JK_S_E310);
    }
    if (put_loader(a, g, NULL, 0) < 0) return message(a, "E320", 1, JK_S_E320, GNAME[g]);   /* r17: laid on, backed up */
    if (!ff_mine_chosen(a, g) && ff_lay_on(a, g, NULL, 0) < 0) return message(a, "E320", 1, JK_S_E320, GNAME[g]);   /* r17: FusionFix */
    if (g == JKIV_GTAIV && v->iv_req) return message(a, "E211", 1, "%s", JK_S_E211);   /* could not be supplied */
    /* your own saves first (r12): when any came in, say so and wait for the next PLAY. Saves waiting with no save
     * folder yet: say once (System/state/import-wait-<g>) how to get one, then PLAY goes on */
    {
        char wm[600];
        game_state(a, g, "import-wait.txt", wm, sizeof wm);
        int ir = jkiv_app_import_saves(a, g);
        if (ir == -2) {
            if (!jk_fs_exists(wm)) {
                (void)write_text(wm, "1\n");
                return message(a, JK_S_SAVES_HEAD, 0, JK_S_IMPORT_WAIT, GLEAF[g]);
            }
        } else {
            (void)jk_fs_remove(wm);
            if (ir != 0 && a->m.screen == JKS_MESSAGE) return -1;
        }
    }
    static JkivCompose c;   /* 140 KB: not on the stack */
    JkivComposeIn in = { GKEY[g], v->exe.recommended, v->fps60, v->hud, a->m.logs_on, a->s->system_root, a->s->logs_dir,
                         a->eng.cap_cheats && a->m.cheats_on };
    if (jkiv_compose(&a->eng, &in, &c, why, cap) != 0) { logf_(a, "compose: %s", why); return message(a, "E402", 1, "%s (%s)", JK_S_E402, why); }
    /* the profile */
    char base[512], bsha[65], name[32];
    snprintf(name, sizeof name, "profile.%s", GKEY[g]);
    if (jkiv_engine_component(&a->eng, name, base, sizeof base, bsha) != 0) return message(a, "E401", 1, "%s", JK_S_E401);
    size_t bl = 0;
    char *btext = jk_fs_read(base, 65536, &bl);
    char got[65];
    if (!btext) return message(a, "E401", 1, "%s", JK_S_E401);
    jk_sha256_hex(btext, bl, got);
    if (strcmp(got, bsha)) { free(btext); return message(a, "E401", 1, "%s", JK_S_E401); }
    char exe_file[64], exe_u[600], exe_w[640], dir_w[640], id[32];
    if (exe_name(v->dir, exe_file, sizeof exe_file) != 0) { free(btext); return message(a, "E202", 1, JK_S_E202, v->dir); }
    pathf(exe_u, sizeof exe_u, "%s/%s", v->dir, exe_file);
    if (jkiv_win_path(exe_u, exe_w, sizeof exe_w) != 0 || jkiv_win_path(v->dir, dir_w, sizeof dir_w) != 0) { free(btext); return message(a, "E202", 1, JK_S_E202, v->dir); }
    snprintf(id, sizeof id, "jkiv-%s", GKEY[g]);
    JkivProfileIn pin = { id, GNAME[g], exe_w, dir_w, GKEY[g] };
    char *prof = jkiv_profile_text(btext, &pin, &c);
    free(btext);
    char pp[512];
    pathf(pp, sizeof pp, "%s/profiles/%s.profile", a->s->system_root, id);
    if (!prof || write_text(pp, prof) != 0) { free(prof); return message(a, "E310", 1, "%s", JK_S_E310); }
    free(prof);
    /* the prefix environment */
    char pd[512];
    prefix_dir(a, g, pd, sizeof pd);
    char fixed[80];
    int fx = repair_registry(a, g, pd, fixed, sizeof fixed);
    if (fx < 0) return message(a, "E303", 1, JK_S_REG_FAIL, fixed);
    int rr = jkiv_reg_set_env(pd, c.env, c.nenv, why, cap);
    if (rr < 0) return message(a, "E302", 1, "%s %s", JK_S_E301, why);
    if (fx > 0) return message(a, JK_S_REG_HEAD, 0, JK_S_REG_MSG, fixed, GKEY[g]);   /* JKIV's settings are in again */
    /* the dxvk conf for this start, the lift mask and the RADV config (read by the vulkan slot) */
    if (c.conf[0]) {
        char csrc[512], csha[65], cdst[512];
        if (jkiv_engine_component(&a->eng, c.conf, csrc, sizeof csrc, csha) != 0) return message(a, "E401", 1, "%s", JK_S_E401);
        pathf(cdst, sizeof cdst, "%s/engine/dxvk.conf", a->s->system_root);
        if (jk_fs_copy_checked(csrc, cdst, csha) != 0) return message(a, "E310", 1, "%s", JK_S_E310);
    }
    char vp[512], vt[64];
    pathf(vp, sizeof vp, "%s/vklift_g.txt", a->s->system_root);
    snprintf(vt, sizeof vt, "%s\n", c.vklift[0] ? c.vklift : "0x0");
    if (write_text(vp, vt) != 0) return message(a, "E310", 1, "%s", JK_S_E310);
    char rp[512];
    static char rt[JKIV_KV_MAX * (sizeof(JkivKV) + 2)];   /* room for every line: none is cut */
    size_t rl = 0;
    rt[0] = 0;
    for (int i = 0; i < c.nradv && rl < sizeof rt - 1; i++) rl += (size_t)snprintf(rt + rl, sizeof rt - rl, "%s=%s\n", c.radv[i].name, c.radv[i].val);
    pathf(rp, sizeof rp, "%s/radvg.env", a->s->system_root);
    if (write_text(rp, rt) != 0) return message(a, "E310", 1, "%s", JK_S_E310);
    /* the server's switch tokens (no file = every lever off) */
    char fp[512];
    pathf(fp, sizeof fp, "%s/engine/flags.txt", a->s->system_root);
    if (c.flags[0]) {
        char ft[80];
        snprintf(ft, sizeof ft, "%s\n", c.flags);
        if (write_text(fp, ft) != 0) return message(a, "E310", 1, "%s", JK_S_E310);
    } else {
        (void)jk_fs_remove(fp);
    }
    {   /* A2 fast waits (jkiv-wine-2): the runtime reads <prefix>/pw_fastwait; its umtx self-test still turns it off */
        char pd[512], fw[600];
        prefix_dir(a, g, pd, sizeof pd);
        if (pathf(fw, sizeof fw, "%s/pw_fastwait", pd) == 0) {
            if (c.fastwait) { if (write_text(fw, "1\n") != 0) logf_(a, "fastwait switch not written: %s", fw); }
            else (void)jk_fs_remove(fw);
        }
        /* r12: decommit keep (jkiv-wine-3) reads <prefix>/pw_decommit_keep = MiB; 0 = no file */
        if (pathf(fw, sizeof fw, "%s/pw_decommit_keep", pd) == 0) {
            if (c.decommit_keep > 0) {
                char v[16];
                snprintf(v, sizeof v, "%d\n", c.decommit_keep);
                if (write_text(fw, v) != 0) logf_(a, "decommit switch not written: %s", fw);
            } else (void)jk_fs_remove(fw);
        }
    }
    seed_cache(a, &c, g);
    seed_radv(a);
    if (a->m.logs_on) {
        char lp[512];
        pathf(lp, sizeof lp, "%s/%s", a->s->logs_dir, GKEY[g]);
        (void)jk_fs_mkdir_p(lp);
        /* the next start checks that the server wrote dxn_server.txt there */
        char mp[600], mt[16];
        snprintf(mt, sizeof mt, "%s\n", GKEY[g]);
        if (pathf(mp, sizeof mp, "%s/state/logcheck.txt", a->s->system_root) == 0) (void)write_text(mp, mt);
    }
    ff_cfg_keys(a, g);
    zolika_keys(a, g);
    if (c.hud_dropped) logf_(a, "hud off for this play: logs need its profile line (%s)", c.hudyield);
    logf_(a, "play %s fps=%d hud=%d logs=%d cheats=%d tier=%s set=%s penv=%d env=%d senv=%zu", GKEY[g], v->fps60 ? 60 : 30, v->hud,
          a->m.logs_on, a->m.cheats_on, v->exe.recommended ? "recommended" : "general", a->eng.id, c.npenv, c.nenv, strlen(c.server_env));
    memset(&a->dec, 0, sizeof a->dec);
    a->dec.start = 1;
    a->dec.game = g;
    a->dec.fps60 = v->fps60;
    jkiv_cpy(a->dec.profile_id, sizeof a->dec.profile_id, id);
    jkiv_cpy(a->dec.exe, sizeof a->dec.exe, exe_w);
    return 0;
}

/* ---- logs & support --------------------------------------------------------------------- */

static int clear_dir(const char *dir)
{
    int n = 0;
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[1024];
        if (jk_fs_join(p, sizeof p, dir, e->d_name) != 0) continue;
        if (jk_fs_is_dir(p)) { n += clear_dir(p); (void)rmdir(p); }
        else if (jk_fs_remove(p) == 0) n++;
    }
    closedir(dp);
    return n;
}

static void add_logs(const char *dir, const char **list, int *n, int max, char store[][512])
{
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while ((e = readdir(dp)) && *n < max) {
        if (e->d_name[0] == '.') continue;
        if (pathf(store[*n], 512, "%s/%s", dir, e->d_name) != 0 || jk_fs_is_dir(store[*n])) continue;
        list[*n] = store[*n];
        (*n)++;
    }
    closedir(dp);
}

/* System/state/folder-<g>.txt for the support bundle: the game folder's subfolders and its program and settings files
 * (top level and plugins/), with size and checksum. No saves, no game data, nothing else by name. */
static int folder_listing(JkivApp *a, int g, char *out, size_t cap)
{
    static const char *const EXT[] = { ".asi", ".dll", ".exe", ".ini", ".cfg", NULL };
    const JkivGameView *v = &a->m.g[g];
    if (v->found != 1 || pathf(out, cap, "%s/state/folder-%s.txt", a->s->system_root, GKEY[g]) != 0) return -1;
    enum { TMAX = 32768 };
    char *t = malloc(TMAX), dir[1024];
    if (!t) return -1;
    size_t n = (size_t)snprintf(t, TMAX, "%s %s\n", GLEAF[g], v->exe.label);
    for (int sub = 0; sub < 2; sub++) {
        if (!sub) jkiv_cpy(dir, sizeof dir, v->dir);
        else if (ci_path(v->dir, "plugins", dir, sizeof dir) != 0) break;
        DIR *dp = opendir(dir);
        if (!dp) continue;
        struct dirent *e;
        while ((e = readdir(dp)) && n + 400 < TMAX) {
            char p[1300], sha[65];
            size_t l = strlen(e->d_name);
            if (e->d_name[0] == '.' || pathf(p, sizeof p, "%s/%s", dir, e->d_name) != 0) continue;
            if (jk_fs_is_dir(p)) { n += (size_t)snprintf(t + n, TMAX - n, "%s%s/\n", sub ? "plugins/" : "", e->d_name); continue; }
            const char *const *x = EXT;
            while (*x && (l < 4 || strcasecmp(e->d_name + l - 4, *x))) x++;
            if (!*x) continue;
            if (jk_fs_sha256(p, sha, NULL) != 0) snprintf(sha, sizeof sha, "?");
            n += (size_t)snprintf(t + n, TMAX - n, "%s%s  %lld  %.16s\n", sub ? "plugins/" : "", e->d_name, jk_fs_size(p), sha);
        }
        closedir(dp);
    }
    int rc = write_text(out, t);
    free(t);
    return rc;
}

static void do_bundle(JkivApp *a)
{
    static char store[48][512];
    const char *list[50];
    int n = 0;
    for (int g = 0; g < JKIV_NGAMES; g++) {
        char p[512];
        pathf(p, sizeof p, "%s/%s", a->s->logs_dir, GKEY[g]);
        add_logs(p, list, &n, 40, store);
        if (n < 46 && pathf(store[n], 512, "%s/profiles/jkiv-%s.profile", a->s->system_root, GKEY[g]) == 0 && jk_fs_exists(store[n])) { list[n] = store[n]; n++; }
        if (n < 46) { game_state(a, g, "install.txt", store[n], 512); if (jk_fs_exists(store[n])) { list[n] = store[n]; n++; } }
        if (n < 46 && folder_listing(a, g, store[n], 512) == 0) { list[n] = store[n]; n++; }
        if (n < 46) { game_state(a, g, "fusionfix.txt", store[n], 512); if (jk_fs_exists(store[n])) { list[n] = store[n]; n++; } }
    }
    if (n < 48 && pathf(store[n], 512, "%s/radvg.env", a->s->system_root) == 0 && jk_fs_exists(store[n])) { list[n] = store[n]; n++; }
    list[n] = NULL;
    char stamp[40] = "";
    if (a->s->wall_time) (void)a->s->wall_time(a->s->ctx, stamp, sizeof stamp);
    JkivGameView *v = &a->m.g[a->m.active];
    char state[200];
    snprintf(state, sizeof state, "%s %s fps=%d hud=%d ff=%d model=%s", GKEY[a->m.active], v->exe.label, v->fps60 ? 60 : 30, v->hud, v->ff,
             a->s->console_model ? a->s->console_model : "unknown");
    JkSupportIn in = { 0 };
    in.data_root = a->s->system_root;
    in.game_dir = v->dir;
    in.files_dir = a->s->files_dir;
    in.logs_dir = a->s->logs_dir;
    in.usb_dir = a->s->usb_dir;
    in.profile_key = GKEY[a->m.active];
    in.build_id = a->m.build_line;
    in.local_user = a->s->local_user;
    in.stamp = stamp[0] ? stamp : NULL;
    in.log_files = list;
    in.state = state;
    in.pace = v->fps60 ? "60" : "30";
    in.release = jk_release_word(&a->m.release);
    int usb = 0;
    if (jk_support_bundle(&in, a->m.bundle_dir, sizeof a->m.bundle_dir, &usb) == 0) {
        a->m.bundle_state = 1;
        a->m.bundle_usb = usb;
        message(a, JK_S_BUNDLE_HEAD, 0, JK_S_BUNDLE_SAVED "\n%s", a->m.bundle_dir, usb ? JK_S_BUNDLE_USB : JK_S_BUNDLE_NO_USB);
    } else {
        a->m.bundle_state = -1;
        message(a, JK_S_BUNDLE_HEAD, 1, "%s", JK_S_BUNDLE_FAILED);
    }
    count_logs(a);
}

/* ---- init and input ---------------------------------------------------------------------- */

const char *jkiv_screen_name(JkivScreen s)
{
    static const char *const N[] = { "home", "settings", "logs", "fusionfix", "folder", "about", "help", "failed", "setup", "message", "repair" };
    return (unsigned)s < sizeof N / sizeof N[0] ? N[s] : "?";
}

int jkiv_app_init(JkivApp *a, const JkivServices *s, JkFrame *frame)
{
    if (!a || !s || !s->product_root || !s->system_root || !s->logs_dir || !s->files_dir) return -1;
    memset(a, 0, sizeof *a);
    a->s = s;
    a->frame = frame;
    (void)jkiv_layout_make(s->product_root, s->system_root, s->logs_dir);
    if (load_engine(a) != 0) logf_(a, "engine set: %s", a->eng_why);
    a->m.build_id = s->build_id;
    {   /* the Official Build badge (r13): <app root>/jkiv-files/release.txt + release.sig; never blocks anything */
        char root[400];
        jkiv_cpy(root, sizeof root, s->files_dir);
        char *cut = strrchr(root, '/');
        if (cut && cut != root && cut[1]) {
            *cut = 0;
            (void)jk_release_verify_in(root, cut + 1, JK_RELEASE_HEADER, s->release_pk ? s->release_pk : JK_RELEASE_PK, &a->m.release);
        } else {
            memset(&a->m.release, 0, sizeof a->m.release);
        }
        logf_(a, "release %s changed=%d files=%d build=%s", jk_release_word(&a->m.release), a->m.release.changed,
              a->m.release.files, a->m.release.version ? a->m.release.version : "-");
    }
    jkiv_cpy(a->m.engine_name, sizeof a->m.engine_name, a->eng_ok ? a->eng.name : "-");
    jkiv_cpy(a->m.engine_id, sizeof a->m.engine_id, a->eng_ok ? a->eng.id : "-");
    {   /* which build this is: the engine set and seed checksums (review #5) */
        char p[600], es[65] = "", ss[65] = "";
        if (pathf(p, sizeof p, "%s/engines/%s/engine.ini", s->files_dir, a->eng_ok ? a->eng.id : "-") == 0 && jk_fs_sha256(p, es, NULL) != 0) es[0] = 0;
        if (pathf(p, sizeof p, "%s/seed/index.txt", s->files_dir) == 0 && jk_fs_sha256(p, ss, NULL) != 0) ss[0] = 0;
        snprintf(a->m.sums, sizeof a->m.sums, "engine set %.8s, seed %.8s", es[0] ? es : "-", ss[0] ? ss : "-");
        snprintf(a->m.build_line, sizeof a->m.build_line, "%s (%s)", s->build_id ? s->build_id : JK_S_VERSION, a->m.sums);
    }
    a->m.cap_fps30 = a->eng.cap_fps30; a->m.cap_fps60 = a->eng.cap_fps60;
    a->m.cap_hud = a->eng.cap_hud; a->m.cap_logs = a->eng.cap_logs;
    a->m.cap_cheats = a->eng.cap_cheats;
    static const char *const COMP[] = { "server", "client", "vcfast.vc", "vcfast.iv", "vulkan", "runtime", NULL };
    for (const char *const *c = COMP; *c && a->m.ncomp < 8; c++) {
        const char *v = jkiv_engine_get(&a->eng, "about", *c);
        if (!v) continue;
        jkiv_cpy(a->m.comp[a->m.ncomp][0], 48, *c);
        jkiv_cpy(a->m.comp[a->m.ncomp][1], 48, v);
        a->m.ncomp++;
    }
    char p[512];
    pathf(p, sizeof p, "%s/state/active.txt", s->system_root);
    a->m.active = ini_int(p, "active", 0) == 1 ? 1 : 0;
    refresh(a);
    a->m.screen = JKS_HOME;
    if (s->start_failure) {
        a->m.screen = JKS_FAILED;
        a->m.failure = s->start_failure;
        a->m.failed_game = s->failed_game == JKIV_VC ? JKIV_VC : JKIV_GTAIV;
        a->m.active = a->m.failed_game;
    }
    {   /* logs self-check: the last PLAY with logs on must have left the server's log */
        char mp[600], key[16] = "", lp[600];
        if (pathf(mp, sizeof mp, "%s/state/logcheck.txt", s->system_root) == 0 && jk_fs_exists(mp)) {
            FILE *fp = fopen(mp, "r");
            if (fp) { if (!fgets(key, sizeof key, fp)) key[0] = 0; fclose(fp); }
            key[strcspn(key, "\r\n")] = 0;
            int g = !strcmp(key, "vc") ? JKIV_VC : JKIV_GTAIV;
            if (pathf(lp, sizeof lp, "%s/%s/dxn_server.txt", s->logs_dir, GKEY[g]) == 0)
                a->m.server_log_missing = jk_fs_exists(lp) ? 0 : 1;
            (void)jk_fs_remove(mp);
            logf_(a, "logs self-check %s: server log %s", GKEY[g], a->m.server_log_missing ? "MISSING" : "ok");
        }
    }
    logf_(a, "open set=%s gtaiv=%s(%d) vc=%s(%d) logs=%d", a->m.engine_id, a->m.g[0].exe.label, a->m.g[0].installed,
          a->m.g[1].exe.label, a->m.g[1].installed, a->m.logs_on);
    return 0;
}

void jkiv_app_free(JkivApp *a)
{
    if (a) jkiv_engine_free(&a->eng);
}

static void set_active(JkivApp *a, int g)
{
    a->m.active = g;
    char p[512], t[32];
    pathf(p, sizeof p, "%s/state/active.txt", a->s->system_root);
    snprintf(t, sizeof t, "active=%d\n", g);
    (void)write_text(p, t);
}

static void go(JkivApp *a, JkivScreen s)
{
    a->m.screen = s;
    if (s == JKS_LOGS) count_logs(a);
}

static int wrap(int v, int n) { return (v % n + n) % n; }

static int set_visible(const JkivApp *a, int item);

static void press_home(JkivApp *a, uint32_t b)
{
    if (b & (JK_PAD_LEFT | JK_PAD_L1)) set_active(a, JKIV_GTAIV);
    else if (b & (JK_PAD_RIGHT | JK_PAD_R1)) set_active(a, JKIV_VC);
    else if (b & JK_PAD_UP) a->m.focus = wrap(a->m.focus - 1, JKIV_HOME_COUNT);
    else if (b & JK_PAD_DOWN) a->m.focus = wrap(a->m.focus + 1, JKIV_HOME_COUNT);
    else if (b & JK_PAD_SQUARE) { refresh(a); }
    else if (b & JK_PAD_CROSS) {
        if (a->m.focus == JKIV_HOME_PLAY) {
            char why[300] = "";
            int pr = jkiv_app_prepare_play(a, a->m.active, why, sizeof why);
            (void)jkiv_open_player_dirs(a->s->product_root, a->s->logs_dir);   /* r15: plugins/ may be new now */
            if (pr == 0) a->done = 1;
        } else if (a->m.focus == JKIV_HOME_SETTINGS) { a->m.set_focus = 0; while (!set_visible(a, a->m.set_focus)) a->m.set_focus++; go(a, JKS_SETTINGS); }
        else { a->m.help_page = 0; go(a, JKS_HELP); }
    }
}

static int set_visible(const JkivApp *a, int item)
{
    if (item == JKIV_SET_FPS) return a->m.cap_fps30 && a->m.cap_fps60;
    if (item == JKIV_SET_HUD) return a->m.cap_hud;
    if (item == JKIV_SET_CHEATS) return a->m.cap_cheats;
    return 1;
}

static void press_settings(JkivApp *a, uint32_t b)
{
    JkivGameView *v = &a->m.g[a->m.active];
    int f = a->m.set_focus;
    if (!set_visible(a, f)) { do f = (f + 1) % JKIV_SET_COUNT; while (!set_visible(a, f)); a->m.set_focus = f; }   /* r17: no FPS row */
    if (b & (JK_PAD_UP | JK_PAD_DOWN)) {
        int d = b & JK_PAD_UP ? -1 : 1;
        do f = wrap(f + d, JKIV_SET_COUNT); while (!set_visible(a, f));
        a->m.set_focus = f;
        return;
    }
    if (b & JK_PAD_CIRCLE) { go(a, JKS_HOME); return; }
    int lr = b & JK_PAD_LEFT ? -1 : b & JK_PAD_RIGHT ? 1 : (b & JK_PAD_CROSS) ? 0 : 2;
    if (lr == 2) return;
    if (f == JKIV_SET_FPS) { v->fps60 = lr < 0 ? 0 : lr > 0 ? 1 : !v->fps60; save_game_settings(a, a->m.active); }
    else if (f == JKIV_SET_HUD) { v->hud = lr < 0 ? 0 : lr > 0 ? 1 : !v->hud; save_game_settings(a, a->m.active); }
    else if (f == JKIV_SET_CHEATS) { a->m.cheats_on = lr < 0 ? 0 : lr > 0 ? 1 : !a->m.cheats_on; save_logs_setting(a); }   /* both games */
    else if (lr == 0 && f == JKIV_SET_FF) { a->m.ff_focus = 0; go(a, JKS_FF); }
    else if (lr == 0 && f == JKIV_SET_LOGS) { a->m.log_focus = 0; go(a, JKS_LOGS); }
    else if (lr == 0 && f == JKIV_SET_FOLDER) go(a, JKS_FOLDER);
    else if (lr == 0 && f == JKIV_SET_REPAIR) { a->m.repair_focus = 0; a->m.repair_confirm = 0; go(a, JKS_REPAIR); }
    else if (lr == 0 && f == JKIV_SET_ABOUT) go(a, JKS_ABOUT);
}

static void press_logs(JkivApp *a, uint32_t b)
{
    if (b & JK_PAD_UP) { a->m.log_focus = wrap(a->m.log_focus - 1, JKIV_LOG_COUNT); return; }
    if (b & JK_PAD_DOWN) { a->m.log_focus = wrap(a->m.log_focus + 1, JKIV_LOG_COUNT); return; }
    if (b & JK_PAD_CIRCLE) { go(a, JKS_SETTINGS); return; }
    int lr = b & JK_PAD_LEFT ? -1 : b & JK_PAD_RIGHT ? 1 : (b & JK_PAD_CROSS) ? 0 : 2;
    if (lr == 2) return;
    if (a->m.log_focus == JKIV_LOG_ENABLE && a->m.cap_logs) {
        a->m.logs_on = lr < 0 ? 0 : lr > 0 ? 1 : !a->m.logs_on;
        save_logs_setting(a);
    } else if (lr == 0 && a->m.log_focus == JKIV_LOG_CLEAR) {
        int n = clear_dir(a->s->logs_dir);
        count_logs(a);
        message(a, JK_S_LOGS_HEAD, 0, JK_S_LOGS_CLEARED, n);
    } else if (lr == 0 && a->m.log_focus == JKIV_LOG_BUNDLE) {
        do_bundle(a);
    }
}

static void press_repair(JkivApp *a, uint32_t b)
{
    if (a->m.repair_confirm) {
        if (b & JK_PAD_CIRCLE) { a->m.repair_confirm = 0; return; }
        if (!(b & JK_PAD_CROSS)) return;
        a->m.repair_confirm = 0;
        int g = a->m.active;
        switch (a->m.repair_focus) {
        case JKIV_REP_FILES: (void)jkiv_app_repair(a, g); break;
        case JKIV_REP_REBUILD: (void)jkiv_app_rebuild_prefix(a, g); break;
        default: (void)jkiv_app_remove_changes(a, g); break;
        }
        (void)jkiv_open_player_dirs(a->s->product_root, a->s->logs_dir);
        return;
    }
    if (b & JK_PAD_UP) a->m.repair_focus = wrap(a->m.repair_focus - 1, JKIV_REP_COUNT);
    else if (b & JK_PAD_DOWN) a->m.repair_focus = wrap(a->m.repair_focus + 1, JKIV_REP_COUNT);
    else if (b & JK_PAD_CIRCLE) go(a, JKS_SETTINGS);
    else if (b & JK_PAD_CROSS) a->m.repair_confirm = 1;
}

static void press_ff(JkivApp *a, uint32_t b)
{
    if (b & (JK_PAD_UP | JK_PAD_DOWN)) { a->m.ff_focus = !a->m.ff_focus; return; }
    if (b & JK_PAD_CIRCLE) { go(a, JKS_SETTINGS); return; }
    if (b & JK_PAD_CROSS) {
        if (a->m.ff_focus == 0) (void)ff_use_jkiv(a, a->m.active);
        else {   /* r17: the choice holds: PLAY no longer lays JKIV's FusionFix on for this game */
            char cp[512];
            ff_choice(a, a->m.active, cp, sizeof cp);
            if (write_text(cp, "mine\n") != 0) logf_(a, "fusionfix choice not saved: %s", cp);
            (void)ff_use_mine(a, a->m.active);
        }
    }
}

int jkiv_app_press(JkivApp *a, uint32_t b)
{
    if (!b) return 0;
    JkivScreen before = a->m.screen;
    switch (a->m.screen) {
    case JKS_HOME: press_home(a, b); break;
    case JKS_SETTINGS: press_settings(a, b); break;
    case JKS_LOGS: press_logs(a, b); break;
    case JKS_FF: press_ff(a, b); break;
    case JKS_REPAIR: press_repair(a, b); break;
    case JKS_FOLDER:
        if (b & JK_PAD_CROSS) refresh(a);
        else if (b & JK_PAD_CIRCLE) go(a, JKS_SETTINGS);
        break;
    case JKS_ABOUT:
        if (b & (JK_PAD_CIRCLE | JK_PAD_CROSS)) go(a, JKS_SETTINGS);
        break;
    case JKS_HELP:
        if (b & (JK_PAD_LEFT | JK_PAD_UP)) a->m.help_page = wrap(a->m.help_page - 1, jkiv_help_pages());
        else if (b & (JK_PAD_RIGHT | JK_PAD_DOWN)) a->m.help_page = wrap(a->m.help_page + 1, jkiv_help_pages());
        else if (b & (JK_PAD_CIRCLE | JK_PAD_CROSS)) go(a, JKS_HOME);
        break;
    case JKS_FAILED:
        if (b & JK_PAD_CROSS) { a->m.failure = NULL; a->m.focus = JKIV_HOME_PLAY; go(a, JKS_HOME); }
        else if (b & JK_PAD_TRIANGLE) { a->m.logs_on = a->m.cap_logs; save_logs_setting(a); a->m.failure = NULL; go(a, JKS_HOME); }
        else if (b & JK_PAD_SQUARE) do_bundle(a);
        else if (b & JK_PAD_CIRCLE) { a->m.failure = NULL; go(a, JKS_HOME); }
        break;
    case JKS_MESSAGE:
        if (b & (JK_PAD_CROSS | JK_PAD_CIRCLE)) go(a, a->m.back == JKS_MESSAGE || a->m.back == JKS_SETUP ? JKS_HOME : a->m.back);
        break;
    case JKS_SETUP:
        break;
    }
    if (a->m.screen != before && a->s->screen) a->s->screen(a->s->ctx, jkiv_screen_name(a->m.screen));
    return 1;
}

/* ---- the run loop ------------------------------------------------------------------------- */

static uint8_t *g_pixels;

void jkiv_release(void)
{
    free(g_pixels);
    g_pixels = NULL;
    jk_art_release();
}

int jkiv_run(const JkivServices *s, JkivDecision *out)
{
    if (!s || !out || !s->present || !s->now_ns || !s->sleep_us) return -1;
    memset(out, 0, sizeof *out);
    if (!g_pixels) g_pixels = malloc((size_t)JK_W * JK_H * 4);
    if (!g_pixels) return -1;
    static JkFrame frame;
    frame = (JkFrame){ g_pixels, JK_W, JK_H, JK_W * 4 };
    static JkivApp app;
    if (jkiv_app_init(&app, s, &frame) != 0) return -1;
    if (s->screen) s->screen(s->ctx, jkiv_screen_name(app.m.screen));
    uint64_t t0 = s->now_ns(s->ctx);
    int rc = 0;
    while (!app.done) {
        if (s->should_quit && s->should_quit(s->ctx)) break;
        uint32_t held = 0, pressed = 0;
        if (s->pad && s->pad(s->ctx, &held, &pressed) == 0 && pressed) jkiv_app_press(&app, pressed);
        if (app.done) break;
        uint64_t ms = (s->now_ns(s->ctx) - t0) / 1000000ull;
        app.m.siren = (int)(ms % 2000u < 1000u ? ms % 1000u * 256u / 1000u : 256u - ms % 1000u * 256u / 1000u);
        jkiv_draw(&frame, &app.m);
        if (s->present(s->ctx, &frame) < 0) { rc = -1; break; }
        s->sleep_us(s->ctx, 16000);
    }
    if (app.done) *out = app.dec;
    jkiv_app_free(&app);
    return rc;
}
