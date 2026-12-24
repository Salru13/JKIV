/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/*
 * JKIV engine set (design section 9): jkiv-files/engines/<set>/engine.ini is
 * pure data. The launcher knows only the sections and how to concatenate them;
 * every knob name and value comes from the set, so a new server, client,
 * vcfast, libvulkan or runtime build is a new set and no code change.
 *
 * engine.ini:
 *   [set]     id, name, abi (must be "jkiv-engine-1"), server_env_sep ("space" default)
 *   [cap]     fps30, fps60, fps_hud, logs = 0|1   (0 hides that row)
 *   [component] <name> = <file in the set dir> <sha256>    (client, vcfast.iv, vcfast.vc, conf30, conf60 ...)
 *   [common], [game.<g>], [tier.<g>]   (tier = the recommended 1.0.8.0 image only),
 *   [fps30], [fps60], [game.<g>.fps30], [game.<g>.fps60], [tier.<g>.fps60] (1.0.8.0 only), [hud.on], [hud.off], [cheats.on],
 *        [logs.on], [logs.off]
 *        penv = NAME=VALUE    a profile "env =" line (at most 5 after merging)
 *        env  = NAME=VALUE    the prefix's HKCU\Environment
 *        senv = NAME=VALUE    one part of DXVK_PS4_SERVER_ENV (<= 259 chars joined)
 *        conf = <component>   the dxvk conf to copy as System/engine/dxvk.conf for this start
 *        vklift = 0x...       System/vklift_g.txt
 *        radv = NAME=VALUE    a System/radvg.env line
 *        fastwait = 0|1      A2 fast waits: the launcher writes (1) or removes (0) <prefix>/pw_fastwait
 *        decommit_keep = N    MiB of decommitted memory the runtime keeps (jkiv-wine-3): <prefix>/pw_decommit_keep = N,
 *                             0 removes the file; 0..4096
 *        hudyield = NAME      over 5 profile lines: this penv NAME yields (the HUD, when logs need the line)
 *        winedebug = ...      the profile's winedebug
 *        flags = ...          System/engine/flags.txt, one line (the server's switch tokens); empty = no file
 *        cacheto = <dir>      where the server keeps this game's DXVK state cache: the shipped warm cache
 *                             (jkiv-files/cache/<g>/<name>.dxvk-cache) goes in at PLAY when the player's is missing
 *                             or smaller (r11; no other source, no bench path)
 *   Later sections win for the same NAME. Values may use @SYS@ (/data/JKIV/System), @LOGS@
 *   (/data/JKIV/Logs/<g>), @LOGSW@ (its Z:\ form), @CACHE@ (System/cache/<g>), @G@ (<g>).
 */
#ifndef JKIV_ENGINE_H
#define JKIV_ENGINE_H

#include <stddef.h>
#include <string.h>

/* copy with truncation, always terminated */
static inline void jkiv_cpy(char *dst, size_t cap, const char *src)
{
    if (!cap) return;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) n = cap - 1;
    if (n) memcpy(dst, src, n);
    dst[n] = 0;
}

#define JKIV_ABI "jkiv-engine-1"
enum { JKIV_ENG_MAX_LINES = 400, JKIV_KV_MAX = 96 };   /* r21: values per list (was 64); one more is an error, never dropped */

typedef struct JkivLine { char sec[40]; char key[24]; char val[320]; } JkivLine;

typedef struct JkivEngine {
    char dir[512];
    char id[40], name[64], abi[40], sep[8];
    int cap_fps30, cap_fps60, cap_hud, cap_logs;
    int cap_asi_loader, cap_cheats;   /* r17: [cap] asi_loader (install UAL as xlive.dll), cheats (the SETTINGS row) */
    JkivLine *lines;
    int n;
} JkivEngine;

/* 0 ok; <0 with why (missing, unreadable, unknown abi). */
int jkiv_engine_load(const char *set_dir, JkivEngine *e, char *why, size_t cap);
void jkiv_engine_free(JkivEngine *e);
/* the first value of sec/key, or NULL */
const char *jkiv_engine_get(const JkivEngine *e, const char *sec, const char *key);
/* [component] name: file path in the set dir + its sha256. 0 ok. */
int jkiv_engine_component(const JkivEngine *e, const char *name, char *path, size_t cap, char sha[65]);

typedef struct JkivKV { char name[64]; char val[300]; } JkivKV;

typedef struct JkivComposeIn {
    const char *game;          /* "gtaiv" / "vc" */
    int tier;                  /* 1: the recommended image (tier section applies) */
    int fps60, hud, logs;
    const char *sys;           /* /data/JKIV/System */
    const char *logs_root;     /* /data/JKIV/Logs */
    int cheats;                /* r17: 1 = [cheats.on] applies (SETTINGS > CHEAT MENU) */
} JkivComposeIn;

typedef struct JkivCompose {
    JkivKV penv[JKIV_KV_MAX]; int npenv;
    JkivKV env[JKIV_KV_MAX];  int nenv;     /* incl. DXVK_PS4_SERVER_ENV when any senv */
    JkivKV senv[JKIV_KV_MAX]; int nsenv;
    JkivKV radv[JKIV_KV_MAX]; int nradv;
    char conf[64];             /* component name */
    char vklift[32];
    char winedebug[96];
    char flags[64];
    char cacheto[300];
    char server_env[400];
    char hudyield[48];         /* a penv NAME dropped first when the lines are over 5 */
    int hud_dropped;           /* 1: that line was dropped (GTA IV + HUD + logs) */
    int fastwait;              /* 1: <prefix>/pw_fastwait = 1 at PLAY (jkiv-wine-2 A2 fast waits) */
    int decommit_keep;         /* MiB: <prefix>/pw_decommit_keep at PLAY (jkiv-wine-3), 0 = no file */
} JkivCompose;

/* 0 ok; <0 with why: more than 5 profile lines, a bad name or value, SERVER_ENV over 259. */
int jkiv_compose(const JkivEngine *e, const JkivComposeIn *in, JkivCompose *out, char *why, size_t cap);

/* The profile text: base (with @ID@ @NAME@ @EXE@ @WORKDIR@ @PREFIX@ @WINEDEBUG@) + one
 * "env = NAME=VALUE" line per penv, appended at the end. Malloc'd, NULL on error. */
typedef struct JkivProfileIn { const char *id, *name, *exe, *workdir, *prefix; } JkivProfileIn;
char *jkiv_profile_text(const char *base, const JkivProfileIn *in, const JkivCompose *c);

/* Set our keys in the [Environment] section of <prefix_dir>/user.reg: every
 * line whose name starts with one of DXVK_ VCFAST_ JKIV_ (ours, composed at each
 * PLAY) is dropped, then the given keys are added. 0 written, 1 already so, <0 why. */
int jkiv_reg_set_env(const char *prefix_dir, const JkivKV *kv, int n, char *why, size_t cap);

#endif
