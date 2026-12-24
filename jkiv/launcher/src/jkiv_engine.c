/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
#define _POSIX_C_SOURCE 200809L
#include "jkiv_engine.h"
#include "jk_fs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fail(char *why, size_t cap, const char *fmt, const char *a)
{
    if (why && cap) snprintf(why, cap, fmt, a ? a : "");
    return -1;
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
    return s;
}

void jkiv_engine_free(JkivEngine *e)
{
    if (!e) return;
    free(e->lines);
    e->lines = NULL;
    e->n = 0;
}

const char *jkiv_engine_get(const JkivEngine *e, const char *sec, const char *key)
{
    for (int i = 0; e && i < e->n; i++)
        if (!strcmp(e->lines[i].sec, sec) && !strcmp(e->lines[i].key, key)) return e->lines[i].val;
    return NULL;
}

static int cap_of(const JkivEngine *e, const char *k)
{
    const char *v = jkiv_engine_get(e, "cap", k);
    return v && !strcmp(v, "1");
}

int jkiv_engine_load(const char *dir, JkivEngine *e, char *why, size_t cap)
{
    memset(e, 0, sizeof *e);
    char p[1024];
    if (!dir || jk_fs_join(p, sizeof p, dir, "engine.ini") != 0) return fail(why, cap, "no engine folder%s", NULL);
    jkiv_cpy(e->dir, sizeof e->dir, dir);
    size_t len = 0;
    char *d = jk_fs_read(p, 1u << 20, &len);
    if (!d) return fail(why, cap, "engine.ini is missing (%s)", p);
    e->lines = calloc(JKIV_ENG_MAX_LINES, sizeof *e->lines);
    if (!e->lines) { free(d); return fail(why, cap, "out of memory%s", NULL); }
    char sec[40] = "";
    char *save = NULL;
    for (char *ln = strtok_r(d, "\n", &save); ln; ln = strtok_r(NULL, "\n", &save)) {
        char *semi = strstr(ln, " ;");
        if (semi) *semi = 0;
        char *s = trim(ln);
        if (!*s || *s == ';' || *s == '#') continue;
        if (*s == '[') {
            char *end = strchr(s, ']');
            if (!end || end - s - 1 >= (long)sizeof sec) { free(d); jkiv_engine_free(e); return fail(why, cap, "engine.ini: bad section %s", s); }
            *end = 0;
            jkiv_cpy(sec, sizeof sec, s + 1);
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq || !sec[0]) { free(d); jkiv_engine_free(e); return fail(why, cap, "engine.ini: bad line %s", s); }
        *eq = 0;
        char *k = trim(s), *v = trim(eq + 1);
        if (e->n >= JKIV_ENG_MAX_LINES || strlen(k) >= sizeof e->lines[0].key || strlen(v) >= sizeof e->lines[0].val) {
            free(d); jkiv_engine_free(e); return fail(why, cap, "engine.ini: line too long or too many lines (%s)", k);
        }
        JkivLine *L = &e->lines[e->n++];
        jkiv_cpy(L->sec, sizeof L->sec, sec);
        jkiv_cpy(L->key, sizeof L->key, k);
        jkiv_cpy(L->val, sizeof L->val, v);
    }
    free(d);
    const char *v;
    jkiv_cpy(e->id, sizeof e->id, (v = jkiv_engine_get(e, "set", "id")) ? v : "");
    jkiv_cpy(e->name, sizeof e->name, (v = jkiv_engine_get(e, "set", "name")) ? v : e->id);
    jkiv_cpy(e->abi, sizeof e->abi, (v = jkiv_engine_get(e, "set", "abi")) ? v : "");
    v = jkiv_engine_get(e, "set", "server_env_sep");
    snprintf(e->sep, sizeof e->sep, "%s", !v || !strcmp(v, "space") ? " " : !strcmp(v, "semicolon") ? ";" : v);
    if (!e->id[0]) { jkiv_engine_free(e); return fail(why, cap, "engine.ini has no [set] id%s", NULL); }
    if (strcmp(e->abi, JKIV_ABI)) { jkiv_engine_free(e); return fail(why, cap, "engine set ABI %s is unknown", e->abi); }
    e->cap_fps30 = cap_of(e, "fps30");
    e->cap_fps60 = cap_of(e, "fps60");
    e->cap_hud = cap_of(e, "fps_hud");
    e->cap_logs = cap_of(e, "logs");
    e->cap_asi_loader = cap_of(e, "asi_loader");
    e->cap_cheats = cap_of(e, "cheats");
    return 0;
}

int jkiv_engine_component(const JkivEngine *e, const char *name, char *path, size_t cap, char sha[65])
{
    const char *v = jkiv_engine_get(e, "component", name);
    if (!v) return -1;
    char file[256] = "", hex[80] = "";
    if (sscanf(v, "%255s %79s", file, hex) != 2 || strlen(hex) != 64 || strstr(file, "..") || file[0] == '/') return -1;
    if (jk_fs_join(path, cap, e->dir, file) != 0) return -1;
    jkiv_cpy(sha, 65, hex);
    return 0;
}

/* ---- composition ---------------------------------------------------------- */

static int subst(const char *v, const JkivComposeIn *in, char *out, size_t cap)
{
    char logs[300], logsw[320], cache[300];
    snprintf(logs, sizeof logs, "%s/%s", in->logs_root, in->game);
    size_t k = 0;
    logsw[k++] = 'Z'; logsw[k++] = ':';
    for (const char *c = logs; *c && k + 1 < sizeof logsw; c++) logsw[k++] = *c == '/' ? '\\' : *c;
    logsw[k] = 0;
    snprintf(cache, sizeof cache, "%s/cache/%s", in->sys, in->game);
    size_t n = 0;
    for (const char *c = v; *c;) {
        const char *rep = NULL;
        size_t skip = 0;
        if (!strncmp(c, "@SYS@", 5)) { rep = in->sys; skip = 5; }
        else if (!strncmp(c, "@LOGSW@", 7)) { rep = logsw; skip = 7; }
        else if (!strncmp(c, "@LOGS@", 6)) { rep = logs; skip = 6; }
        else if (!strncmp(c, "@CACHE@", 7)) { rep = cache; skip = 7; }
        else if (!strncmp(c, "@G@", 3)) { rep = in->game; skip = 3; }
        if (rep) {
            size_t rl = strlen(rep);
            if (n + rl + 1 > cap) return -1;
            memcpy(out + n, rep, rl); n += rl; c += skip;
        } else {
            if (n + 2 > cap) return -1;
            out[n++] = *c++;
        }
    }
    out[n] = 0;
    return 0;
}

/* NAME=VALUE into list (last wins, replacing the earlier one in place) */
static int put_kv(JkivKV *list, int *n, const char *nv, const JkivComposeIn *in, char *why, size_t cap)
{
    char buf[400];
    if (subst(nv, in, buf, sizeof buf) != 0) return fail(why, cap, "engine value too long: %s", nv);
    char *eq = strchr(buf, '=');
    if (!eq || eq == buf) return fail(why, cap, "engine line is not NAME=VALUE: %s", nv);
    *eq = 0;
    const char *name = buf, *val = eq + 1;
    if (strlen(name) >= sizeof list[0].name || strlen(val) >= sizeof list[0].val) return fail(why, cap, "engine value too long: %s", nv);
    for (const char *c = name; *c; c++)
        if (!(isalnum((unsigned char)*c) || *c == '_')) return fail(why, cap, "bad name in engine line: %s", nv);
    for (int i = 0; i < *n; i++)
        if (!strcmp(list[i].name, name)) { jkiv_cpy(list[i].val, sizeof list[i].val, val); return 0; }
    if (*n >= JKIV_KV_MAX) return fail(why, cap, "too many engine values, no room for %s", name);
    jkiv_cpy(list[*n].name, sizeof list[0].name, name);
    jkiv_cpy(list[*n].val, sizeof list[0].val, val);
    (*n)++;
    return 0;
}

static int apply_section(const JkivEngine *e, const char *sec, const JkivComposeIn *in, JkivCompose *o, char *why, size_t cap)
{
    for (int i = 0; i < e->n; i++) {
        const JkivLine *L = &e->lines[i];
        if (strcmp(L->sec, sec)) continue;
        int rc = 0;
        if (!strcmp(L->key, "penv")) rc = put_kv(o->penv, &o->npenv, L->val, in, why, cap);
        else if (!strcmp(L->key, "env")) rc = put_kv(o->env, &o->nenv, L->val, in, why, cap);
        else if (!strcmp(L->key, "senv")) rc = put_kv(o->senv, &o->nsenv, L->val, in, why, cap);
        else if (!strcmp(L->key, "radv")) rc = put_kv(o->radv, &o->nradv, L->val, in, why, cap);
        else if (!strcmp(L->key, "conf")) jkiv_cpy(o->conf, sizeof o->conf, L->val);
        else if (!strcmp(L->key, "vklift")) jkiv_cpy(o->vklift, sizeof o->vklift, L->val);
        else if (!strcmp(L->key, "winedebug")) jkiv_cpy(o->winedebug, sizeof o->winedebug, L->val);
        else if (!strcmp(L->key, "flags")) jkiv_cpy(o->flags, sizeof o->flags, L->val);
        else if (!strcmp(L->key, "fastwait")) {
            if (strcmp(L->val, "0") && strcmp(L->val, "1")) return fail(why, cap, "fastwait must be 0 or 1 (%s)", L->val);
            o->fastwait = L->val[0] == '1';   /* the last section wins: [game.vc] fastwait = 0 overrides [common] */
        }
        else if (!strcmp(L->key, "decommit_keep")) {
            char *end = NULL;
            long v = strtol(L->val, &end, 10);
            if (!L->val[0] || !end || *end || v < 0 || v > 4096) return fail(why, cap, "decommit_keep must be 0..4096 (%s)", L->val);
            o->decommit_keep = (int)v;
        }
        else if (!strcmp(L->key, "hudyield")) jkiv_cpy(o->hudyield, sizeof o->hudyield, L->val);
        else if (!strcmp(L->key, "cacheto")) {
            char *dst = o->cacheto;
            if (subst(L->val, in, dst, sizeof o->cacheto) != 0) return fail(why, cap, "engine value too long: %s", L->val);
        }
        else if (!strcmp(L->key, "unset")) {   /* drop a NAME set by an earlier section */
            for (JkivKV *lists[] = { o->penv, o->env, o->senv }, **l = lists; l < lists + 3; l++) {
                int *cnt = *l == o->penv ? &o->npenv : *l == o->env ? &o->nenv : &o->nsenv;
                for (int j = 0; j < *cnt; j++)
                    if (!strcmp((*l)[j].name, L->val)) { memmove(&(*l)[j], &(*l)[j + 1], sizeof **l * (size_t)(*cnt - j - 1)); (*cnt)--; j--; }
            }
        }
        if (rc) return rc;
    }
    return 0;
}

static const char *const PROFILE_PREFIXES[] = { "PW_", "DXVK_", "VKD3D_", "MESA_", "GALLIUM_", "ZINK_", "RADV_", "VK_", NULL };

int jkiv_compose(const JkivEngine *e, const JkivComposeIn *in, JkivCompose *o, char *why, size_t cap)
{
    memset(o, 0, sizeof *o);
    snprintf(o->winedebug, sizeof o->winedebug, "-all");
    char sec[64];
    const char *g = in->game;
    const char *fps = in->fps60 ? "fps60" : "fps30";
    const char *order[10];
    char s1[64], s2[64], s3[64], s4[64];
    snprintf(s1, sizeof s1, "game.%s", g);
    snprintf(s2, sizeof s2, "tier.%s", g);
    snprintf(s3, sizeof s3, "game.%s.%s", g, fps);
    snprintf(s4, sizeof s4, "tier.%s.%s", g, fps);   /* r21: a frame setting that needs vcfast.asi, so never without it */
    int k = 0;
    order[k++] = "common";
    order[k++] = s1;
    if (in->tier) order[k++] = s2;
    order[k++] = fps;
    order[k++] = s3;
    if (in->tier) order[k++] = s4;
    if (in->cheats) order[k++] = "cheats.on";
    order[k++] = in->hud ? "hud.on" : "hud.off";
    order[k++] = in->logs ? "logs.on" : "logs.off";
    for (int i = 0; i < k; i++) {
        jkiv_cpy(sec, sizeof sec, order[i]);
        if (apply_section(e, sec, in, o, why, cap) != 0) return -1;
    }
    if (o->npenv > 5 && o->hudyield[0])
        for (int j = 0; j < o->npenv; j++)
            if (!strcmp(o->penv[j].name, o->hudyield)) {
                memmove(&o->penv[j], &o->penv[j + 1], sizeof o->penv[0] * (size_t)(o->npenv - j - 1));
                o->npenv--;
                o->hud_dropped = 1;
                break;
            }
    if (o->npenv > 5) return fail(why, cap, "the engine set gives more than 5 profile env lines (%s)", e->id);
    for (int i = 0; i < o->npenv; i++) {
        int ok = 0;
        for (const char *const *p = PROFILE_PREFIXES; *p; p++) if (!strncmp(o->penv[i].name, *p, strlen(*p))) ok = 1;
        if (!ok) return fail(why, cap, "profile env name not allowed: %s", o->penv[i].name);
        if (strlen(o->penv[i].val) > 96) return fail(why, cap, "profile env value over 96 chars: %s", o->penv[i].name);
        for (const char *c = o->penv[i].val; *c; c++)
            if (!(isalnum((unsigned char)*c) || strchr("_+-,.=:/", *c))) return fail(why, cap, "profile env value has a bad character: %s", o->penv[i].name);
    }
    if (o->nsenv) {
        size_t n = 0;
        for (int i = 0; i < o->nsenv; i++) {
            int w = snprintf(o->server_env + n, sizeof o->server_env - n, "%s%s=%s", i ? e->sep : "", o->senv[i].name, o->senv[i].val);
            if (w < 0 || (size_t)w >= sizeof o->server_env - n) return fail(why, cap, "DXVK_PS4_SERVER_ENV too long%s", NULL);
            n += (size_t)w;
        }
        if (n > 259) return fail(why, cap, "DXVK_PS4_SERVER_ENV is over 259 chars (%s)", e->id);
        char nv[420];
        snprintf(nv, sizeof nv, "DXVK_PS4_SERVER_ENV=%s", o->server_env);
        if (put_kv(o->env, &o->nenv, nv, in, why, cap) != 0) return -1;
    }
    return 0;
}

char *jkiv_profile_text(const char *base, const JkivProfileIn *in, const JkivCompose *c)
{
    if (!base || !in || !c) return NULL;
    size_t cap = strlen(base) + 4096;
    char *out = malloc(cap);
    if (!out) return NULL;
    size_t n = 0;
    for (const char *p = base; *p;) {
        const char *rep = NULL;
        size_t skip = 0;
        if (!strncmp(p, "@ID@", 4)) { rep = in->id; skip = 4; }
        else if (!strncmp(p, "@NAME@", 6)) { rep = in->name; skip = 6; }
        else if (!strncmp(p, "@EXE@", 5)) { rep = in->exe; skip = 5; }
        else if (!strncmp(p, "@WORKDIR@", 9)) { rep = in->workdir; skip = 9; }
        else if (!strncmp(p, "@PREFIX@", 8)) { rep = in->prefix; skip = 8; }
        else if (!strncmp(p, "@WINEDEBUG@", 11)) { rep = c->winedebug; skip = 11; }
        if (rep) {
            size_t rl = strlen(rep);
            if (n + rl + 1 >= cap) { free(out); return NULL; }
            memcpy(out + n, rep, rl); n += rl; p += skip;
        } else {
            if (*p == '\r') { p++; continue; }
            if (n + 2 >= cap) { free(out); return NULL; }
            out[n++] = *p++;
        }
    }
    if (n && out[n - 1] != '\n') out[n++] = '\n';
    for (int i = 0; i < c->npenv; i++) {
        int w = snprintf(out + n, cap - n, "env = %s=%s\n", c->penv[i].name, c->penv[i].val);
        if (w < 0 || (size_t)w >= cap - n) { free(out); return NULL; }
        n += (size_t)w;
    }
    out[n] = 0;
    return out;
}

/* ---- user.reg [Environment] ------------------------------------------------ */

static const char *const OURS[] = { "\"DXVK_", "\"VCFAST_", "\"JKIV_", NULL };

int jkiv_reg_set_env(const char *prefix_dir, const JkivKV *kv, int n, char *why, size_t cap)
{
    char reg[1024];
    if (!prefix_dir || jk_fs_join(reg, sizeof reg, prefix_dir, "user.reg") != 0) return fail(why, cap, "no prefix folder%s", NULL);
    size_t len = 0;
    char *d = jk_fs_read(reg, 64u << 20, &len);
    if (!d) return fail(why, cap, "user.reg in the prefix is missing or unreadable%s", NULL);
    /* our block: escaped values */
    size_t bcap = 256;
    for (int i = 0; i < n; i++) bcap += strlen(kv[i].name) + 2 * strlen(kv[i].val) + 8;
    char *block = malloc(bcap);
    char *out = malloc(len + bcap + 128);
    if (!block || !out) { free(block); free(out); free(d); return fail(why, cap, "out of memory%s", NULL); }
    size_t bl = 0;
    for (int i = 0; i < n; i++) {
        bl += (size_t)snprintf(block + bl, bcap - bl, "\"%s\"=\"", kv[i].name);
        for (const char *c = kv[i].val; *c; c++) {
            if (*c == '\\' || *c == '"') block[bl++] = '\\';
            if (*c == '\n' || *c == '\r') continue;
            block[bl++] = *c;
        }
        block[bl++] = '"';
        block[bl++] = '\n';
    }
    block[bl] = 0;

    size_t ol = 0, pos = 0;
    int in_env = 0, found = 0, inserted = 0;
    while (pos < len) {
        char *nl = memchr(d + pos, '\n', len - pos);
        size_t ll = nl ? (size_t)(nl - (d + pos)) : len - pos;
        const char *line = d + pos;
        size_t next = pos + ll + (nl ? 1 : 0);
        if (ll && line[0] == '[') {
            if (in_env && !inserted) { memcpy(out + ol, block, bl); ol += bl; inserted = 1; }
            in_env = ll >= 13 && !memcmp(line, "[Environment]", 13);
            if (in_env) found = 1;
        } else if (in_env) {
            int ours = 0;
            for (const char *const *o = OURS; *o; o++) if (ll >= strlen(*o) && !memcmp(line, *o, strlen(*o))) ours = 1;
            if (ours) { pos = next; continue; }
            if (ll == 0 || (ll == 1 && line[0] == '\r')) {   /* the blank line that ends the key */
                if (!inserted) { memcpy(out + ol, block, bl); ol += bl; inserted = 1; }
            }
        }
        memcpy(out + ol, line, ll + (nl ? 1 : 0));
        ol += ll + (nl ? 1 : 0);
        pos = next;
    }
    if (in_env && !inserted) {
        if (ol && out[ol - 1] != '\n') out[ol++] = '\n';
        memcpy(out + ol, block, bl); ol += bl; inserted = 1;
    }
    if (!found) {
        if (ol && out[ol - 1] != '\n') out[ol++] = '\n';
        ol += (size_t)sprintf(out + ol, "\n[Environment] %ld\n", (long)time(NULL));
        memcpy(out + ol, block, bl); ol += bl;
    }
    int rc;
    if (ol == len && !memcmp(out, d, len)) rc = 1;
    else rc = jk_fs_write_atomic(reg, out, ol) == 0 ? 0 : fail(why, cap, "user.reg could not be written%s", NULL);
    free(block); free(out); free(d);
    return rc;
}
