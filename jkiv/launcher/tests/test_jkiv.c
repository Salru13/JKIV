#include <sys/stat.h>
#include <ctype.h>
/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* JKIV: game detection, the std-38 engine set, install + PLAY on a fake package, goldens of every screen. */
#include "jk_test.h"
#include "jk_tmp.h"
#include "jk_fs.h"
#include "jk_png.h"
#include "jk_strings.h"
#include "jk_art.h"
#include "jk_sha256.h"
#include "jkiv_app.h"
#include "jkiv_engine.h"
#include "jkiv_game.h"
#include "jk_sign.h"

#include <stdint.h>

static const char *const SREG[2] = {
    "WINE REGISTRY Version 2\n;; All keys relative to REGISTRY\\\\Machine\n\n#arch=win64\n\n[Software\\\\Test] 1794011080\n#time=1dd6e4e6106a200\n"
    "\"A\"=\"9000\"\n\"B\"=dword:00000001\n",
    "WINE REGISTRY Version 2\n;; All keys relative to REGISTRY\\\\User\\\\.Default\n\n#arch=win64\n\n[Software\\\\Test] 1794011076\n\"C\"=\"x\"\n",
};
static char T[256], FILES[320], ROOT[320], SYS[340], LOGS[340];

static void put_bin(const char *path, const unsigned char *d, size_t n)
{
    char dir[1024];
    snprintf(dir, sizeof dir, "%s", path);
    for (char *p = dir + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(dir, 0755); *p = '/'; }
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fwrite(d, 1, n, f);
    fclose(f);
}

static void wr32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }

/* a minimal PE32 with SizeOfImage and a VS_FIXEDFILEINFO */
static void fake_exe(const char *path, uint32_t soi, unsigned a, unsigned b, unsigned c, unsigned d)
{
    unsigned char x[0x400];
    memset(x, 0, sizeof x);
    x[0] = 'M'; x[1] = 'Z';
    wr32(x + 0x3c, 0x80);
    memcpy(x + 0x80, "PE\0\0", 4);
    x[0x98] = 0x0b; x[0x99] = 0x01;
    wr32(x + 0x98 + 56, soi);
    static const unsigned char sig[4] = { 0xBD, 0x04, 0xEF, 0xFE };
    memcpy(x + 0x200, sig, 4);
    wr32(x + 0x208, a << 16 | b);
    wr32(x + 0x20c, c << 16 | d);
    put_bin(path, x, sizeof x);
}

static int file_has(const char *path, const char *needle)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static char buf[1 << 20];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    return strstr(buf, needle) != NULL;
}

static int file_is(const char *path, const char *text)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    return !strcmp(buf, text);
}

static const char REG[] = "WINE REGISTRY Version 2\n;; All keys relative to \\\\User\\\\S-1-5-21-0-0-0-1000\n\n"
                          "[Environment] 1700000000\n\"TEMP\"=\"C:\\\\users\\\\prospero\\\\Temp\"\n\"DXVK_OLD\"=\"1\"\n\n"
                          "[Software\\\\Wine] 1700000000\n\n";

static void make_package(void)
{
    tmp_dir(T, sizeof T);
    snprintf(FILES, sizeof FILES, "%s/app/jkiv-files", T);
    snprintf(ROOT, sizeof ROOT, "%s/JKIV", T);
    snprintf(SYS, sizeof SYS, "%s/System", ROOT);
    snprintf(LOGS, sizeof LOGS, "%s/Logs", ROOT);
    char src[400], cmd[4096];
    snprintf(src, sizeof src, "%s/src", T);
    tmp_put(src, "d3d9.dll", "client 8b6ab5d1 stand-in\n");
    tmp_put(src, "vcfast-vc.asi", "vcfast vc stand-in\n");
    tmp_put(src, "vcfast-iv.asi", "vcfast iv stand-in\n");
    tmp_put(src, "xlive.dll", "ual stand-in\n");
    tmp_put(src, "XLivelessAddon.asi", "xla stand-in\n");
    tmp_put(src, "XLivelessAddon.ini", "[MAIN]\nCustomSavePath = \"Profiles\"\n");
    tmp_put(src, "dxvk30.conf", "[GTAIV.exe]\nd3d9.maxFrameRate = 30\n");
    tmp_put(src, "dxvk60.conf", "[GTAIV.exe]\nd3d9.maxFrameRate = 60\n");
    tmp_put(FILES, "engines/engines.ini", "[engines]\ndefault = std-38\n");
    snprintf(cmd, sizeof cmd,
             "JK_TEST_UNPINNED=1 python3 -I %s/../engines/make_engine_set.py %s/../engines/std-38 %s/engines/std-38 "
             "d3d9.dll=%s/d3d9.dll vcfast-vc.asi=%s/vcfast-vc.asi vcfast-iv.asi=%s/vcfast-iv.asi "
             "dxvk30.conf=%s/dxvk30.conf dxvk60.conf=%s/dxvk60.conf xlive.dll=%s/xlive.dll "
             "XLivelessAddon.asi=%s/XLivelessAddon.asi XLivelessAddon.ini=%s/XLivelessAddon.ini >/dev/null",
             JK_ROOT_DIR, JK_ROOT_DIR, FILES, src, src, src, src, src, src, src, src);
    if (system(cmd) != 0) { fprintf(stderr, "make_engine_set failed\n"); exit(2); }
    /* the seed: three folders and the three registry files */
    char sha[65], rel[128], idx[1024], seed[400];
    snprintf(seed, sizeof seed, "%s/seed", FILES);
    jk_sha256_hex(REG, strlen(REG), sha);
    snprintf(rel, sizeof rel, "objects/%s", sha);
    tmp_put(seed, rel, REG);
    snprintf(idx, sizeof idx, "JKSEED 1\nd drive_c\nd drive_c/windows\nd drive_c/windows/syswow64\nf %s %zu user.reg obj\n", sha, strlen(REG));
    for (int i = 0; i < 2; i++) {
        jk_sha256_hex(SREG[i], strlen(SREG[i]), sha);
        snprintf(rel, sizeof rel, "objects/%s", sha);
        tmp_put(seed, rel, SREG[i]);
        size_t il = strlen(idx);
        snprintf(idx + il, sizeof idx - il, "f %s %zu %s obj\n", sha, strlen(SREG[i]), i ? "userdef.reg" : "system.reg");
    }
    tmp_put(seed, "index.txt", idx);
    /* GTA IV 1.0.8.0 with a foreign vcfast.asi, VC with its requirements */
    char p[600];
    snprintf(p, sizeof p, "%s/GTAIV/GTAIV.exe", ROOT);
    fake_exe(p, JKIV_SOI_IV, 1, 0, 8, 0);
    snprintf(p, sizeof p, "%s/GTAIV", ROOT);
    tmp_put(p, "vcfast.asi", "the player's own asi\n");
    snprintf(p, sizeof p, "%s/VC/GTAIV.exe", ROOT);
    fake_exe(p, JKIV_SOI_VC, 1, 0, 8, 0);
    snprintf(p, sizeof p, "%s/VC", ROOT);
    tmp_put(p, "xlive.dll", "ual\n");
    tmp_put(p, "update/readme.txt", "x\n");
}

static int presents;
static int s_present(void *c, const JkFrame *f) { (void)c; (void)f; presents++; return 0; }
static uint64_t s_now(void *c) { (void)c; static uint64_t t; return t += 1000000; }
static void s_sleep(void *c, uint32_t us) { (void)c; (void)us; }

static JkivServices services(void)
{
    static const char *roots[1];
    static char app[320];
    snprintf(app, sizeof app, "%s/app", T);
    roots[0] = app;
    JkivServices s = { 0 };
    s.present = s_present; s.now_ns = s_now; s.sleep_us = s_sleep;
    s.product_root = ROOT; s.system_root = SYS; s.logs_dir = LOGS; s.files_dir = FILES;
    s.app_roots = roots; s.napp_roots = 1;
    s.build_id = "JKIV 1.00";
    return s;
}

static void exe_versions(void)
{
    char d[300], p[400];
    tmp_dir(d, sizeof d);
    snprintf(p, sizeof p, "%s/GTAIV.exe", d);
    JkivExe e;
    fake_exe(p, JKIV_SOI_IV, 1, 0, 8, 0);
    jkiv_exe_inspect(d, &e);
    CHECK(e.state == JKIV_EXE_OK && e.recommended && !strcmp(e.variant, "iv"));
    fake_exe(p, 0x1000000, 1, 0, 7, 0);
    jkiv_exe_inspect(d, &e);
    CHECK(e.state == JKIV_EXE_OK && !e.recommended && !strcmp(e.label, "1.0.7.0"));
    fake_exe(p, 0x1000000, 1, 2, 0, 59);
    jkiv_exe_inspect(d, &e);
    CHECK(e.complete_edition && !e.recommended);
    tmp_rm_rf(d);
}

static void compose_limits(void)
{
    JkivEngine e;
    char set[400], why[300] = "";
    snprintf(set, sizeof set, "%s/engines/std-38", FILES);
    CHECK(jkiv_engine_load(set, &e, why, sizeof why) == 0);
    CHECK(!strcmp(e.id, "std-38") && !e.cap_fps30 && e.cap_fps60 && e.cap_hud && e.cap_logs);   /* r17: one frame mode */
    CHECK(e.cap_asi_loader && e.cap_cheats);
    static JkivCompose c;
    for (int g = 0; g < 2; g++)
        for (int f = 0; f < 2; f++)
            for (int l = 0; l < 4; l++) {
                JkivComposeIn in = { g ? "vc" : "gtaiv", 1, f, l >> 1, l & 1, "/data/JKIV/System", "/data/JKIV/Logs", 0 };
                CHECK(jkiv_compose(&e, &in, &c, why, sizeof why) == 0);
                CHECK(c.npenv <= 5);
                CHECK(strlen(c.server_env) <= 259);
                CHECK(!strcmp(c.vklift, "0x4cd"));
                CHECK(!strcmp(c.flags, "diet scfast dskip texup vbmask"));
                {   /* 30: the strict PACE + frame grid; 60: hold pacer (r16), no grid */
                    const char *pace = strstr(c.server_env, "DXVK_PS4_PACE=");
                    CHECK(pace && !strstr(pace + 1, "DXVK_PS4_PACE="));
                    CHECK(f ? !strncmp(pace, "DXVK_PS4_PACE=60v/4000/12/2/4/5000", 34) && (pace[34] == 0 || !isalnum((unsigned char)pace[34]))
                                  : !strncmp(pace, "DXVK_PS4_PACE=60v/999/4/1/4/60000", 33));
                    int grid = 0;
                    for (int i = 0; i < c.nenv; i++) grid |= !strcmp(c.env[i].name, "VCFAST_FRAMEGRID");
                    CHECK(grid == !f);
                    /* planned flips (60p + SIMDT) ship in no game: owner 2026-12-24 felt no difference, not worth the control delay */
                    int simdt = 0;
                    for (int i = 0; i < c.nenv; i++) if (!strcmp(c.env[i].name, "VCFAST_SIMDT")) simdt++;
                    CHECK(!simdt);
                    for (int i = 0; i < c.npenv; i++) CHECK(strcmp(c.penv[i].name, "DXVK_PS4_PACE"));
                }
                CHECK(!strstr(c.server_env, "STATE_CACHE_DIR"));
                CHECK(!(l & 1) || strstr(c.server_env, "DXVK_PS4_LOGS=1"));
                /* r11 (review): the server opens dxn_server.txt only with a log folder. SERVER_ENV has no room
                 * (223 + LOGS + dir = 278 > 259): it goes as a profile line, which reaches the server (V193
                 * route, fps-choice G4V32 evidence). GTA IV + HUD + logs would be 6 lines: the HUD line yields. */
                {
                    char want[80];
                    snprintf(want, sizeof want, "/data/JKIV/Logs/%s", g ? "vc" : "gtaiv");
                    int dir = 0, hud = 0;
                    for (int i = 0; i < c.npenv; i++) {
                        dir |= !strcmp(c.penv[i].name, "DXVK_PS4_LOG_DIR") && !strcmp(c.penv[i].val, want);
                        hud |= !strcmp(c.penv[i].name, "DXVK_PS4_FPS_HUD");
                    }
                    CHECK(dir == (l & 1));
                    CHECK(hud == ((l >> 1) && !(g == 0 && (l & 1))));
                    CHECK(!strstr(c.server_env, "LOG_DIR"));
                    CHECK(c.hud_dropped == (g == 0 && l == 3));
                }
                /* common 3 (+ GTA IV cache 1) (+ HUD 1) (+ log dir 1), at most 5 */
                CHECK(c.npenv == ((g ? 3 : 4) + (l >> 1) + (l & 1) > 5 ? 5 : (g ? 3 : 4) + (l >> 1) + (l & 1)));
                int race = 0;
                for (int i = 0; i < c.nenv; i++) race |= !strcmp(c.env[i].name, "DXVK_PS4_RACE_LOCK") && !strcmp(c.env[i].val, "0");
                CHECK(race);
                CHECK(!strcmp(c.conf, f ? "conf60" : "conf30"));
                CHECK(strstr(c.server_env, !f ? "DXVK_PS4_PACE=60v/999/4/1/4/60000" : "DXVK_PS4_PACE=60v/4000/12/2/4/5000") != NULL);
            }
    JkivComposeIn in = { "gtaiv", 1, 0, 0, 0, "/data/JKIV/System", "/data/JKIV/Logs", 0 };
    CHECK(jkiv_compose(&e, &in, &c, why, sizeof why) == 0);
    CHECK(strlen(c.server_env) == 223);      /* the v37 SERVER_ENV, byte for byte */
    int popcap = 0, dedup = 0;
    for (int i = 0; i < c.nenv; i++) { if (!strcmp(c.env[i].name, "VCFAST_POPCAP")) popcap = 1; if (!strcmp(c.env[i].name, "VCFAST_DEDUP")) dedup = 1; }
    CHECK(popcap && dedup);                  /* POPCAP on GTA IV too (night campaign: car spikes 13 -> 1) */
    JkivComposeIn gen = { "gtaiv", 0, 0, 0, 0, "/data/JKIV/System", "/data/JKIV/Logs", 0 };
    CHECK(jkiv_compose(&e, &gen, &c, why, sizeof why) == 0);
    dedup = 0;
    for (int i = 0; i < c.nenv; i++) if (!strncmp(c.env[i].name, "VCFAST_", 7)) dedup = 1;
    CHECK(!dedup);                           /* general tier: no extra patches */
    /* six profile lines are refused */
    JkivEngine bad = e;
    JkivLine extra[8];
    memset(extra, 0, sizeof extra);
    bad.lines = calloc((size_t)e.n + 2, sizeof *bad.lines);
    memcpy(bad.lines, e.lines, sizeof *e.lines * (size_t)e.n);
    snprintf(bad.lines[e.n].sec, 40, "game.vc");
    snprintf(bad.lines[e.n].key, 24, "penv");
    snprintf(bad.lines[e.n].val, 320, "PW_EXTRA=1");
    bad.lines[e.n + 1] = bad.lines[e.n];
    snprintf(bad.lines[e.n + 1].val, 320, "PW_EXTRA2=1");
    bad.n = e.n + 2;   /* VC: common 3 + HUD 1 + 2 = 6 > 5 */
    JkivComposeIn vc = { "vc", 1, 0, 1, 0, "/data/JKIV/System", "/data/JKIV/Logs", 0 };
    CHECK(jkiv_compose(&bad, &vc, &c, why, sizeof why) < 0);
    free(bad.lines);
    jkiv_engine_free(&e);
}

static void play_flow(void)
{
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.eng_ok);
    CHECK(a.m.g[0].exe.recommended && a.m.g[1].exe.recommended);
    CHECK(a.m.g[1].req_missing == 0);
    CHECK(a.m.g[0].installed == JKIV_INST_NONE);
    char why[300] = "", p[600];
    CHECK(a.m.g[0].fps60 == 1);   /* r11: Up to 60 FPS is the default; r17: the only mode */
    jkiv_app_free(&a);
    tmp_put(SYS, "games/gtaiv/settings.ini", "fps60=0\nhud=0\nfpsv=2\n");
    /* r17: a saved r16 "30 FPS lock" resolves to the single hold mode and is saved so */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].fps60 == 1);
    snprintf(p, sizeof p, "%s/games/gtaiv/settings.ini", SYS);
    CHECK(file_has(p, "fps60=1\n") && !file_has(p, "fps60=0"));
    /* GTA IV (the one frame mode) */
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(!strcmp(a.dec.profile_id, "jkiv-gtaiv") && a.dec.start == 1);
    CHECK(strstr(a.dec.exe, "Z:\\") == a.dec.exe && strstr(a.dec.exe, "\\GTAIV\\GTAIV.exe"));
    snprintf(p, sizeof p, "%s/prefixes/gtaiv/drive_c/windows/syswow64/d3d9.dll", SYS);
    CHECK(file_is(p, "client 8b6ab5d1 stand-in\n"));
    snprintf(p, sizeof p, "%s/GTAIV/vcfast.asi", ROOT);
    CHECK(file_is(p, "vcfast iv stand-in\n"));
    snprintf(p, sizeof p, "%s/backup/gtaiv/nostamp/vcfast.asi", SYS);
    CHECK(file_is(p, "the player's own asi\n"));
    snprintf(p, sizeof p, "%s/profiles/jkiv-gtaiv.profile", SYS);
    CHECK(file_has(p, "prefix = gtaiv\n") && file_has(p, "id = jkiv-gtaiv\n") && file_has(p, "winedebug = -all\n"));
    CHECK(file_has(p, "env = DXVK_CONFIG_FILE=") && !file_has(p, "PW_SERVER_PRIO") && file_has(p, "env = PW_SYNC_SPIN_US=0\n"));
    snprintf(p, sizeof p, "%s/prefixes/gtaiv/user.reg", SYS);
    CHECK(file_has(p, "\"DXVK_PS4_SERVER_ENV\"=\"DXVK_PS4_MAIN_SLICES=3,") && file_has(p, "\"VCFAST_DEDUP\"=\"4\""));
    CHECK(file_has(p, "\"VCFAST_POPCAP\"=\"on:1024\"") && !file_has(p, "DXVK_OLD") && file_has(p, "\"TEMP\"="));
    CHECK(file_has(p, "\"DXVK_LOG_LEVEL\"=\"none\""));
    snprintf(p, sizeof p, "%s/vklift_g.txt", SYS);
    CHECK(file_is(p, "0x4cd\n"));
    /* r12 (lead): A2 fast waits OFF (lost wakes can hang a start): fastwait = 0 -> no <prefix>/pw_fastwait */
    CHECK(!tmp_exists(SYS, "prefixes/gtaiv/pw_fastwait"));
    /* r12 (owner): decommit keep 128 MiB on by default: engine.ini decommit_keep = 128 -> <prefix>/pw_decommit_keep
     * (jkiv-wine-3 reads the file; not a profile line: GTA IV has no free one) */
    snprintf(p, sizeof p, "%s/prefixes/gtaiv/pw_decommit_keep", SYS);
    CHECK(file_is(p, "128\n"));
    snprintf(p, sizeof p, "%s/radvg.env", SYS);
    CHECK(file_has(p, "ORBIS_ARENA_MIB=256\n") && file_has(p, "ORBIS_ARENA_EXT_MIB=1792\n") && !file_has(p, "MESA_LOG_FILE"));
    /* r11: the RADV cache folder reaches the driver only through radvg.env (libvulkan has its own environ) */
    CHECK(file_has(p, "MESA_SHADER_CACHE_DIR=") && file_has(p, "/cache/radv\n"));
    snprintf(p, sizeof p, "%s/engine/dxvk.conf", SYS);
    CHECK(file_has(p, "maxFrameRate = 60"));   /* r17: never the 30 conf */
    snprintf(p, sizeof p, "%s/prefixes/gtaiv/user.reg", SYS);
    CHECK(file_has(p, "DXVK_PS4_PACE=60v/4000/12/2/4/5000") && !file_has(p, "VCFAST_SIMDT") && !file_has(p, "PACE=60p") && !file_has(p, "VCFAST_FRAMEGRID") && !file_has(p, "PACE=60v/999/"));
    snprintf(p, sizeof p, "%s/engine/flags.txt", SYS);
    CHECK(file_is(p, "diet scfast dskip texup vbmask\n"));
    /* I1: logs off writes no launcher log anywhere */
    CHECK(!tmp_exists(SYS, "state/launcher.log") && !tmp_exists(LOGS, "launcher.log"));
    /* installed now; GTA IV 60 with logs on: no second install */
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].installed == JKIV_INST_OK);
    a.m.g[0].fps60 = 1;
    a.m.logs_on = 1;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    snprintf(p, sizeof p, "%s/engine/dxvk.conf", SYS);
    CHECK(file_has(p, "maxFrameRate = 60"));
    snprintf(p, sizeof p, "%s/prefixes/gtaiv/user.reg", SYS);
    CHECK(file_has(p, "DXVK_PS4_PACE=60v/4000/12/2/4/5000") && file_has(p, "\"VCFAST_LOG\"=\"Z:\\\\") && !file_has(p, "DXVK_LOG_LEVEL\"=\"none"));
    snprintf(p, sizeof p, "%s/radvg.env", SYS);
    CHECK(file_has(p, "MESA_LOG_FILE=") && file_has(p, "/Logs/gtaiv/radv.log"));
    /* I1: logs on: the launcher log is Logs/launcher.log, never System/state */
    CHECK(tmp_exists(LOGS, "launcher.log") && !tmp_exists(SYS, "state/launcher.log"));
    /* VC */
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    CHECK(!strcmp(a.dec.profile_id, "jkiv-vc"));
    snprintf(p, sizeof p, "%s/VC/vcfast.asi", ROOT);
    CHECK(file_is(p, "vcfast vc stand-in\n"));
    snprintf(p, sizeof p, "%s/prefixes/vc/user.reg", SYS);
    CHECK(file_has(p, "\"VCFAST_POPCAP\"=\"on:1024\"") && file_has(p, "\"VCFAST_SHADOW_SMALL\"=\"0.03125\""));
    snprintf(p, sizeof p, "%s/profiles/jkiv-vc.profile", SYS);
    CHECK(file_has(p, "env = PW_SYNC_SPIN_US=0\n") && file_has(p, "prefix = vc\n") && !file_has(p, "PW_SERVER_PRIO"));
    /* a changed component means "Update needed" */
    snprintf(p, sizeof p, "%s/games/vc/install.txt", SYS);
    tmp_put(SYS, "games/vc/install.txt", "set std-37\n");
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[1].installed == JKIV_INST_UPDATE);
    CHECK(a.m.g[0].installed == JKIV_INST_OK);
    jkiv_app_free(&a);
}

static void missing_vc_requirements_block_play(void)
{
    char p[600];
    snprintf(p, sizeof p, "%s/VC/xlive.dll", ROOT);
    unlink(p);
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[1].req_missing == JKIV_REQ_LOADER);
    char why[200];
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) < 0);
    CHECK(a.m.screen == JKS_MESSAGE && !strcmp(a.m.msg_head, "E210"));
    tmp_put(ROOT, "VC/xlive.dll", "ual\n");
    jkiv_app_free(&a);
}

/* I3: a non-recommended exe gets only the general patches: a JKIV-placed vcfast.asi is moved to backup and
 * journaled; a player's own vcfast.asi stays */
static void general_exe_drops_jkiv_vcfast(void)
{
    char p[600], buf[4096];
    snprintf(p, sizeof p, "%s/GTAIV/GTAIV.exe", ROOT);
    fake_exe(p, 0x1000000, 1, 0, 7, 0);
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(!a.m.g[0].exe.recommended && a.m.g[0].installed == JKIV_INST_UPDATE);
    char why[300] = "";
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(!tmp_exists(ROOT, "GTAIV/vcfast.asi"));
    CHECK(tmp_get(SYS, "backup/gtaiv/nostamp-2/vcfast.asi", buf, sizeof buf) > 0 && !strcmp(buf, "vcfast iv stand-in\n"));
    CHECK(tmp_get(SYS, "backup/gtaiv/nostamp/vcfast.asi", buf, sizeof buf) > 0 && !strcmp(buf, "the player's own asi\n"));
    char ivsha[65];
    jk_sha256_hex("vcfast iv stand-in\n", strlen("vcfast iv stand-in\n"), ivsha);
    CHECK(tmp_get(SYS, "games/gtaiv/install.txt", buf, sizeof buf) > 0);
    CHECK(strstr(buf, "journal vcfast.asi") && strstr(buf, ivsha) && strstr(buf, "removed") && strstr(buf, "backup/gtaiv/nostamp-2"));
    /* the record still matches: installed, the journal lines do not count */
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].installed == JKIV_INST_OK);
    /* a player's own vcfast.asi on a general exe is left alone */
    tmp_put(ROOT, "GTAIV/vcfast.asi", "another player asi\n");
    tmp_put(SYS, "games/gtaiv/install.txt", "set old\n");
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(tmp_get(ROOT, "GTAIV/vcfast.asi", buf, sizeof buf) > 0 && !strcmp(buf, "another player asi\n"));
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/GTAIV/vcfast.asi", ROOT);
    unlink(p);
    snprintf(p, sizeof p, "%s/GTAIV/GTAIV.exe", ROOT);
    fake_exe(p, JKIV_SOI_IV, 1, 0, 8, 0);
}

/* I4: 1.0.8.0 GTA IV without an ASI loader: the extra patches cannot load, the panel says so */
static void gtaiv_without_asi_loader(void)
{
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].exe.recommended && a.m.g[0].loader_missing);
    CHECK(!a.m.g[1].loader_missing);
    /* r11 (review #7): FusionFix needs an ASI loader on every image: the FUSIONFIX screen says so */
    CHECK(a.m.g[0].no_asi_loader && !a.m.g[1].no_asi_loader);
    CHECK(strstr(JK_S_FF_NEED_LOADER, "ASI loader") != NULL);
    /* (review #11) the setup screen says what the first start copies */
    CHECK(strstr(JK_S_SETUP_BODY, "330 MB") != NULL);
    jkiv_app_free(&a);
    tmp_put(ROOT, "GTAIV/DINPUT8.dll", "ual\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(!a.m.g[0].loader_missing && !a.m.g[0].no_asi_loader);
    jkiv_app_free(&a);
    char p[600];
    snprintf(p, sizeof p, "%s/GTAIV/DINPUT8.dll", ROOT);
    unlink(p);
}

static int wall_n;
static int s_wall(void *c, char *out, size_t cap) { (void)c; snprintf(out, cap, "2026-12-11_00%02d", ++wall_n); return 0; }

static void ff_put(const char *rel, const char *text, char *list, size_t cap)
{
    char dir[400], sha[65];
    snprintf(dir, sizeof dir, "%s/fusionfix/gtaiv", FILES);
    tmp_put(dir, rel, text);
    jk_sha256_hex(text, strlen(text), sha);
    size_t n = strlen(list);
    snprintf(list + n, cap - n, "%s %s\n", sha, rel);
}

/* I5: USE JKIV'S journals only files it changed and keeps the first backup; USE MINE puts the player's back */
static void fusionfix_journal(void)
{
    char list[2048] = "", dir[400], buf[4096];
    ff_put("plugins/GTAIV.EFLC.FusionFix.asi", "ff ours asi\n", list, sizeof list);
    ff_put("plugins/GTAIV.EFLC.FusionFix.ini", "ff ini\n", list, sizeof list);
    ff_put("update/x.dat", "ff data\n", list, sizeof list);
    snprintf(dir, sizeof dir, "%s/fusionfix/gtaiv", FILES);
    tmp_put(dir, "files.txt", list);
    tmp_put(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.asi", "player ff asi\n");
    tmp_put(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.ini", "ff ini\n");
    JkivServices s = services();
    s.wall_time = s_wall;
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].ff_shipped && a.m.g[0].ff == JKIV_FF_YOURS);
    a.m.active = 0;
    a.m.screen = JKS_FF; a.m.ff_focus = 0;
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(a.m.g[0].ff == JKIV_FF_JKIV);
    CHECK(tmp_get(SYS, "games/gtaiv/fusionfix.txt", buf, sizeof buf) > 0);
    CHECK(strstr(buf, "put plugins/GTAIV.EFLC.FusionFix.asi\n") && strstr(buf, "put update/x.dat\n"));
    CHECK(!strstr(buf, "put plugins/GTAIV.EFLC.FusionFix.ini"));
    char first[128] = "";
    const char *bl = strstr(buf, "backup ");
    CHECK(bl != NULL);
    if (bl) sscanf(bl, "backup %127s", first);
    /* again: same journal, the first backup kept */
    a.m.screen = JKS_FF; a.m.ff_focus = 0;
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(tmp_get(SYS, "games/gtaiv/fusionfix.txt", buf, sizeof buf) > 0);
    char again[160];
    snprintf(again, sizeof again, "backup %s\n", first);
    CHECK(first[0] && strstr(buf, again) && strstr(buf, "put plugins/GTAIV.EFLC.FusionFix.asi\n"));
    /* USE MINE: the player's asi back, the equal ini stays, our data gone */
    a.m.screen = JKS_FF; a.m.ff_focus = 1;
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(tmp_get(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.asi", buf, sizeof buf) > 0 && !strcmp(buf, "player ff asi\n"));
    CHECK(tmp_exists(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.ini"));
    CHECK(!tmp_exists(ROOT, "GTAIV/update/x.dat"));
    jkiv_app_free(&a);
    char p[600];
    snprintf(p, sizeof p, "%s/fusionfix", FILES); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/GTAIV/plugins", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/GTAIV/update", ROOT); tmp_rm_rf(p);
    CHECK(tmp_exists(SYS, "games/gtaiv/ff-choice.txt"));   /* r17: USE MINE is remembered */
    snprintf(p, sizeof p, "%s/games/gtaiv/ff-choice.txt", SYS); unlink(p);
}

/* I6: the FusionFix cfg keys are set wherever the cfg is (any letter case, plugins/ or the game folder) */
static void fusionfix_cfg_anywhere(void)
{
    static const char CFG[] = "[MAIN]\r\nGraphicsAPI = 1\r\nWindowed = 0\r\n\r\n[FRAMELIMIT]\r\nFpsLimitPreset = 7\r\n";
    tmp_put(ROOT, "GTAIV/PLUGINS/gtaiv.eflc.fusionfix.cfg", CFG);
    tmp_put(ROOT, "VC/GTAIV.EFLC.FusionFix.cfg", CFG);
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    a.m.g[0].fps60 = 1;
    char why[300] = "", buf[4096];
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    static const char WANT[] = "[MAIN]\r\nGraphicsAPI = 0\r\nWindowed = 0\r\n\r\n[FRAMELIMIT]\r\nFpsLimitPreset = 2\r\n";
    CHECK(tmp_get(ROOT, "GTAIV/PLUGINS/gtaiv.eflc.fusionfix.cfg", buf, sizeof buf) > 0 && !strcmp(buf, WANT));
    CHECK(tmp_get(ROOT, "VC/GTAIV.EFLC.FusionFix.cfg", buf, sizeof buf) > 0 && !strcmp(buf, WANT));
    jkiv_app_free(&a);
    char p[600];
    snprintf(p, sizeof p, "%s/GTAIV/PLUGINS", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/VC/GTAIV.EFLC.FusionFix.cfg", ROOT); unlink(p);
}

/* r20: with FusionFix in the folder PLAY turns ZolikaPatch's clashing BikeFeetFix off (one line, the rest byte for byte),
 * a second PLAY changes nothing, REMOVE turns it on again and keeps what the player changed since */
static void zolika_bike_fix(void)
{
    static const char ZI[] = "[Options]\r\n; previously TLAD-exclusive (patch 5+)\r\nBikeFeetFix=1\r\nBikeFeetFixOther=1\r\nBikePhoneAnimsFix=0\r\n";
    static const char WANT[] = "[Options]\r\n; previously TLAD-exclusive (patch 5+)\r\nBikeFeetFix=0\r\nBikeFeetFixOther=1\r\nBikePhoneAnimsFix=0\r\n";
    static const char LATER[] = "[Options]\r\nBikeFeetFix = 0\r\nBikePhoneAnimsFix=1\r\n", BACK[] = "[Options]\r\nBikeFeetFix = 1\r\nBikePhoneAnimsFix=1\r\n";
    tmp_put(ROOT, "VC/plugins/zolikapatch.INI", ZI);
    tmp_put(ROOT, "VC/plugins/GTAIV.EFLC.FusionFix.asi", "a FusionFix\n");
    tmp_put(ROOT, "GTAIV/ZolikaPatch.ini", "BikeFeetFix=0\n");
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    char why[300] = "", buf[4096], p[600];
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    CHECK(tmp_get(ROOT, "VC/plugins/zolikapatch.INI", buf, sizeof buf) > 0 && !strcmp(buf, WANT));
    CHECK(tmp_get(SYS, "backup/vc/zolika-ini/plugins/ZolikaPatch.ini", buf, sizeof buf) > 0 && !strcmp(buf, ZI));
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    CHECK(tmp_get(ROOT, "VC/plugins/zolikapatch.INI", buf, sizeof buf) > 0 && !strcmp(buf, WANT));
    CHECK(tmp_get(ROOT, "GTAIV/ZolikaPatch.ini", buf, sizeof buf) > 0 && !strcmp(buf, "BikeFeetFix=0\n"));
    tmp_put(ROOT, "VC/plugins/zolikapatch.INI", LATER);
    CHECK(jkiv_app_remove_changes(&a, JKIV_VC) >= 1);
    CHECK(tmp_get(ROOT, "VC/plugins/zolikapatch.INI", buf, sizeof buf) > 0 && !strcmp(buf, BACK));
    CHECK(!tmp_exists(SYS, "backup/vc/zolika-ini/plugins/ZolikaPatch.ini"));
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/VC/plugins", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/GTAIV/ZolikaPatch.ini", ROOT); unlink(p);
}

static void zk_ini(int g, const char *text) { tmp_put(ROOT, g ? "VC/plugins/ZolikaPatch.ini" : "GTAIV/plugins/ZolikaPatch.ini", text); }
static int zk_is(int g, const char *text)
{
    char buf[4096];
    int n = tmp_get(ROOT, g ? "VC/plugins/ZolikaPatch.ini" : "GTAIV/plugins/ZolikaPatch.ini", buf, sizeof buf);
    if (n > 0 && !strcmp(buf, text)) return 1;
    fprintf(stderr, "ini is: %s\n", n > 0 ? buf : "(none)");
    return 0;
}

/* r21: NoPhysicsSleep goes to 0 at PLAY in Vice City only, and REMOVE gives every key the value the player had */
static void zolika_physics_sleep(void)
{
    static const char REC[] = "backup/vc/zolika-ini/plugins/ZolikaPatch.ini.values", OLD[] = "backup/vc/zolika-ini/plugins/ZolikaPatch.ini";
    JkivServices s = services();
    static JkivApp a;
    char why[300] = "", buf[4096], p[600];
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
#define PLAY_VC CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0)
#define REMOVE_VC (void)jkiv_app_remove_changes(&a, JKIV_VC)
    /* 1. a fresh pack, no FusionFix in the folder: only NoPhysicsSleep changes; comments and look-alikes stay; undo = the same bytes */
    static const char F1[] = "[Options]\r\nBikeFeetFix=1\r\n; NoPhysicsSleep=1 is slow\r\nNoPhysicsSleep=1\r\nNoPhysicsSleepX=1\r\nSkipIntro=0";
    zk_ini(1, F1);
    PLAY_VC;
    CHECK(zk_is(1, "[Options]\r\nBikeFeetFix=1\r\n; NoPhysicsSleep=1 is slow\r\nNoPhysicsSleep=0\r\nNoPhysicsSleepX=1\r\nSkipIntro=0"));
    PLAY_VC;   /* again: the record still holds the player's 1 */
    CHECK(tmp_get(SYS, REC, buf, sizeof buf) > 0 && !strcmp(buf, "NoPhysicsSleep=1\n"));
    REMOVE_VC;
    CHECK(zk_is(1, F1) && !tmp_exists(SYS, REC) && !tmp_exists(SYS, OLD));
    /* 2. FusionFix there, the other spelling, NoPhysicsSleep as the last line without a line end */
    static const char F2[] = "[Options]\nBikeFeetFix = 1\n  nophysicssleep  =  1 ; note";
    tmp_put(ROOT, "VC/plugins/GTAIV.EFLC.FusionFix.asi", "a FusionFix\n");
    zk_ini(1, F2);
    PLAY_VC;
    CHECK(zk_is(1, "[Options]\nBikeFeetFix = 0\n  nophysicssleep  =  0 ; note"));
    REMOVE_VC;
    CHECK(zk_is(1, F2));
    /* 3. a player who already ran r20: BikeFeetFix is 0 and the whole-file copy exists; since then he changed SkipIntro and
     *    set NoPhysicsSleep to 2. REMOVE: 1 from the copy, 2 from the ini as it was at the r21 PLAY, his SkipIntro */
    tmp_put(SYS, OLD, "[Options]\r\nBikeFeetFix=1\r\nNoPhysicsSleep=1\r\nSkipIntro=0\r\n");
    zk_ini(1, "[Options]\r\nBikeFeetFix = 0\r\nNoPhysicsSleep=2\r\nSkipIntro=1\r\n");
    PLAY_VC;
    CHECK(zk_is(1, "[Options]\r\nBikeFeetFix = 0\r\nNoPhysicsSleep=0\r\nSkipIntro=1\r\n"));
    REMOVE_VC;
    CHECK(zk_is(1, "[Options]\r\nBikeFeetFix = 1\r\nNoPhysicsSleep=2\r\nSkipIntro=1\r\n"));
    CHECK(!tmp_exists(SYS, REC) && !tmp_exists(SYS, OLD));
    /* 4. the r20 copy, REMOVE before any r21 PLAY: only BikeFeetFix, the player's own NoPhysicsSleep 0 stays 0 */
    tmp_put(SYS, OLD, "BikeFeetFix=1\nNoPhysicsSleep=1\n");
    zk_ini(1, "BikeFeetFix = 0\nNoPhysicsSleep=0\n");
    REMOVE_VC;
    CHECK(zk_is(1, "BikeFeetFix = 1\nNoPhysicsSleep=0\n"));
    /* 5. the player's own 0 before r21 is never turned into 1, also not when BikeFeetFix is recorded */
    PLAY_VC;
    CHECK(zk_is(1, "BikeFeetFix = 0\nNoPhysicsSleep=0\n"));
    REMOVE_VC;
    CHECK(zk_is(1, "BikeFeetFix = 1\nNoPhysicsSleep=0\n"));
    /* 6. a value the player set after PLAY stays at REMOVE */
    zk_ini(1, "NoPhysicsSleep=1\n");
    PLAY_VC;
    zk_ini(1, "NoPhysicsSleep=3\n");
    REMOVE_VC;
    CHECK(zk_is(1, "NoPhysicsSleep=3\n"));
    /* 7. the pack copied in again between two PLAYs: 0 again, and the undo is the newest value */
    zk_ini(1, "NoPhysicsSleep=2\n");
    PLAY_VC;
    zk_ini(1, "NoPhysicsSleep=1\n");
    PLAY_VC;
    CHECK(zk_is(1, "NoPhysicsSleep=0\n"));
    REMOVE_VC;
    CHECK(zk_is(1, "NoPhysicsSleep=1\n"));
    /* 8. the key is not there: nothing is added, no record */
    zk_ini(1, "[Options]\nSkipIntro=0\n");
    PLAY_VC;
    CHECK(zk_is(1, "[Options]\nSkipIntro=0\n") && !tmp_exists(SYS, REC) && !tmp_exists(SYS, OLD));
    /* 9. GTA IV: the same ini there is not touched without FusionFix, and NoPhysicsSleep never */
    zk_ini(0, "BikeFeetFix=1\nNoPhysicsSleep=1\n");
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(zk_is(0, "BikeFeetFix=1\nNoPhysicsSleep=1\n"));
    /* 10. the record cannot be written: the ini is left alone (never a change that cannot be undone), the game still starts */
    if (geteuid() != 0) {
        zk_ini(1, F1);
        snprintf(p, sizeof p, "%s/backup/vc/zolika-ini/plugins", SYS);
        CHECK(jk_fs_mkdir_p(p) == 0 && chmod(p, 0555) == 0);
        PLAY_VC;
        CHECK(zk_is(1, F1));
        CHECK(chmod(p, 0755) == 0);
        /* 11. the ini cannot be written at REMOVE: its record stays for the next REMOVE */
        PLAY_VC;
        snprintf(p, sizeof p, "%s/VC/plugins", ROOT);
        CHECK(chmod(p, 0555) == 0);
        REMOVE_VC;
        CHECK(tmp_exists(SYS, REC));
        CHECK(chmod(p, 0777) == 0);
        REMOVE_VC;
        CHECK(!tmp_exists(SYS, REC) && zk_is(1, F1) == 1);
    }
#undef PLAY_VC
#undef REMOVE_VC
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/VC/plugins", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/GTAIV/plugins", ROOT); tmp_rm_rf(p);
}

/* r21: PLAY looks at the folder as it is now, and vcfast.asi on disk decides, not only the record */
static void vcfast_follows_the_package(void)
{
    static const char *const LEAF[2] = { "GTAIV", "VC" }, *const KEY[2] = { "gtaiv", "vc" };
    static const char *const OURS[2] = { "vcfast iv stand-in\n", "vcfast vc stand-in\n" };
    JkivServices s = services();
    static JkivApp a;
    char why[300] = "", asi[700], rel[80], p[700], dir[600];
    for (int g = 0; g < 2; g++) {
        snprintf(dir, sizeof dir, "%s/%s", ROOT, LEAF[g]);
        snprintf(asi, sizeof asi, "%s/vcfast.asi", dir);
        snprintf(rel, sizeof rel, "%s/vcfast.asi", LEAF[g]);
        CHECK(jkiv_app_init(&a, &s, NULL) == 0);
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && file_is(asi, OURS[g]));
        /* an r20 folder: its vcfast.asi and its record (another checksum), then the r21 launcher opens */
        size_t n = 0;
        snprintf(p, sizeof p, "%s/games/%s/install.txt", SYS, KEY[g]);
        char *rec = jk_fs_read(p, 1 << 20, &n), sha[65];
        jk_sha256_hex(OURS[g], strlen(OURS[g]), sha);
        CHECK(rec != NULL);
        char *hit = rec ? strstr(rec, sha) : NULL;
        CHECK(hit != NULL);
        if (hit) { memset(hit, 'a', 64); CHECK(jk_fs_write_atomic(p, rec, n) == 0); }
        free(rec);
        tmp_put(ROOT, rel, "vcfast of r20\n");
        jkiv_app_free(&a);
        CHECK(jkiv_app_init(&a, &s, NULL) == 0);
        CHECK(a.m.g[g].installed == JKIV_INST_UPDATE);
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && a.dec.start == 1 && file_is(asi, OURS[g]));
        /* the record says r21, the file is an old one / the other game's / gone, all after JKIV opened: no rescan by hand */
        static const char *const WRONG[] = { "vcfast of r20\n", "other", NULL };
        for (const char *const *w = WRONG; *w; w++) {
            tmp_put(ROOT, rel, !strcmp(*w, "other") ? OURS[!g] : *w);
            CHECK(a.m.g[g].installed == JKIV_INST_OK);
            CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && file_is(asi, OURS[g]));
        }
        CHECK(unlink(asi) == 0);
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && file_is(asi, OURS[g]));
        /* opened with the wrong file there: "Update needed", not "Ready" */
        tmp_put(ROOT, rel, "vcfast of r20\n");
        jkiv_app_free(&a);
        CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[g].installed == JKIV_INST_UPDATE);
        /* a write-protected folder: a clear message, no start, the old file whole */
        if (geteuid() != 0) {
            CHECK(chmod(dir, 0555) == 0);
            memset(&a.dec, 0, sizeof a.dec);
            CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) != 0 && a.dec.start == 0);
            CHECK(!strcmp(a.m.msg_head, "E320") && a.m.msg_bad && strstr(a.m.msg, "the game was not started"));
            CHECK(file_is(asi, "vcfast of r20\n"));
            CHECK(chmod(dir, 0777) == 0);
        }
        /* the disk full at any one write: the game never starts with the wrong vcfast.asi, no half file, and no start = a message */
        int stopped = 0;
        for (int k = 0; k < 40; k++) {
            tmp_put(ROOT, rel, "vcfast of r20\n");
            memset(&a.dec, 0, sizeof a.dec);
            a.m.screen = JKS_HOME; a.m.msg[0] = 0;
            jk_fs_fail_after = k;
            int rc = jkiv_app_prepare_play(&a, g, why, sizeof why);
            int hitk = jk_fs_fail_after < 0;
            jk_fs_fail_after = -1;
            if (a.dec.start) CHECK(rc == 0 && file_is(asi, OURS[g]));
            else { stopped++; CHECK(rc != 0 && a.m.screen == JKS_MESSAGE && a.m.msg_bad && a.m.msg[0]); }
            CHECK(file_is(asi, OURS[g]) || file_is(asi, "vcfast of r20\n"));
            if (!hitk) break;
        }
        CHECK(stopped >= 4);
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && file_is(asi, OURS[g]));
        jkiv_app_free(&a);
    }
    /* the folder came by FTP after JKIV opened; then GTAIV.exe one folder too deep */
    snprintf(dir, sizeof dir, "%s/GTAIV/GTAIV.exe", ROOT);
    snprintf(p, sizeof p, "%s/GTAIV/My Game/GTAIV.exe", ROOT);
    CHECK(jk_fs_mkdir_parent(p) == 0 && rename(dir, p) == 0);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].exe.state == JKIV_EXE_NONE);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) != 0 && !strcmp(a.m.msg_head, "E201") && strstr(a.m.msg, "folder My Game"));
    CHECK(rename(p, dir) == 0);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    snprintf(p, sizeof p, "%s/GTAIV/My Game", ROOT); CHECK(rmdir(p) == 0);
    jkiv_app_free(&a);
}

/* r21: a stop (disk full) in the middle of setting aside or laying FusionFix on leaves nothing that cannot be put back */
static void journals_come_first(void)
{
    JkivServices s = services();
    static JkivApp a;
    char why[300] = "", p[700], ch[700], buf[256];
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    tmp_put(ROOT, "VC/plugins/bass.dll", "bass\n");
    jk_fs_fail_after = 0;   /* the journal */
    CHECK(jkiv_app_set_aside(&a, JKIV_VC, buf, sizeof buf) < 0);
    jk_fs_fail_after = -1;
    CHECK(tmp_exists(ROOT, "VC/plugins/bass.dll"));
    CHECK(jkiv_app_set_aside(&a, JKIV_VC, buf, sizeof buf) == 1 && jkiv_app_restore_set_aside(&a, JKIV_VC) == 1);
    CHECK(tmp_exists(ROOT, "VC/plugins/bass.dll"));
    snprintf(p, sizeof p, "%s/VC/plugins/bass.dll", ROOT); unlink(p);
    /* FusionFix: whichever write fails, USE MINE brings the player's own file back */
    char h[65], idx[200];
    jk_sha256_hex("jkiv ff\n", 8, h);
    snprintf(idx, sizeof idx, "%s plugins/GTAIV.EFLC.FusionFix.asi\n", h);
    tmp_put(FILES, "fusionfix/vc/plugins/GTAIV.EFLC.FusionFix.asi", "jkiv ff\n");
    tmp_put(FILES, "fusionfix/vc/files.txt", idx);
    snprintf(p, sizeof p, "%s/VC/plugins/GTAIV.EFLC.FusionFix.asi", ROOT);
    for (int k = 0; k < 30; k++) {
        tmp_put(ROOT, "VC/plugins/GTAIV.EFLC.FusionFix.asi", "player ff\n");
        jk_fs_fail_after = k;
        (void)jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why);
        int hit = jk_fs_fail_after < 0;
        jk_fs_fail_after = -1;
        CHECK(file_is(p, "player ff\n") || file_is(p, "jkiv ff\n"));
        a.m.active = JKIV_VC; a.m.screen = JKS_FF; a.m.ff_focus = 1;
        jkiv_app_press(&a, JK_PAD_CROSS);
        CHECK(file_is(p, "player ff\n"));
        snprintf(ch, sizeof ch, "%s/games/vc/ff-choice.txt", SYS); unlink(ch);
        if (!hit) break;
    }
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/fusionfix", FILES); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/VC/plugins", ROOT); tmp_rm_rf(p);
}

/* r11 (owner): warm caches ship in the PKG. At PLAY the shipped DXVK state cache goes in when the player's file is
 * missing or smaller (a bigger player cache is never touched); the shipped RADV cache tree fills only missing files.
 * No bench path is read. */
static long long fsize(const char *dir, const char *rel)
{
    char p[700];
    snprintf(p, sizeof p, "%s/%s", dir, rel);
    return jk_fs_size(p);
}

/* a version 10 state cache with entries id..last of data bytes each */
static size_t dx_cache(unsigned char *b, unsigned data, unsigned id, unsigned last)
{
    static const unsigned char head[12] = "DXVK\x0a";
    memcpy(b, head, 12);
    size_t at = 12;
    for (; id <= last; id++) {
        unsigned w = 17u | data << 8;
        memcpy(b + at, &w, 4);
        memset(b + at + 4, (int)id, 20 + data);
        at += 24 + data;
    }
    return at;
}

static void warm_caches(void)
{
    char big[300], small[40];
    memset(big, 'S', sizeof big - 1); big[sizeof big - 1] = 0;
    memset(small, 's', sizeof small - 1); small[sizeof small - 1] = 0;
    tmp_put(FILES, "cache/gtaiv/dxvk-native.dxvk-cache", big);
    tmp_put(FILES, "cache/vc/dxvk-native.dxvk-cache", big);
    tmp_put(FILES, "cache/radv/mesa_shader_cache/ab/one", "shipped one\n");
    tmp_put(FILES, "cache/radv/mesa_shader_cache/cd/two", "shipped two\n");
    tmp_put(FILES, "cache/radv/index", "shipped index\n");
    char p[600];
    snprintf(p, sizeof p, "%s/cache", SYS); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/dxvk-native.dxvk-cache", SYS); unlink(p);
    tmp_put(SYS, "cache/radv/mesa_shader_cache/ab/one", "the player's own\n");
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    char why[300] = "", buf[512];
    /* missing: copied in (GTA IV to cache/gtaiv, VC to the server's System/ fallback) */
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(fsize(SYS, "cache/gtaiv/dxvk-native.dxvk-cache") == (long long)strlen(big));
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    CHECK(fsize(SYS, "dxvk-native.dxvk-cache") == (long long)strlen(big));
    /* radv: missing files copied, the player's file kept */
    CHECK(tmp_get(SYS, "cache/radv/mesa_shader_cache/cd/two", buf, sizeof buf) > 0 && !strcmp(buf, "shipped two\n"));
    CHECK(tmp_get(SYS, "cache/radv/index", buf, sizeof buf) > 0 && !strcmp(buf, "shipped index\n"));
    CHECK(tmp_get(SYS, "cache/radv/mesa_shader_cache/ab/one", buf, sizeof buf) > 0 && !strcmp(buf, "the player's own\n"));
    /* a smaller player cache is replaced; a bigger one is never touched */
    tmp_put(SYS, "cache/gtaiv/dxvk-native.dxvk-cache", small);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(fsize(SYS, "cache/gtaiv/dxvk-native.dxvk-cache") == (long long)strlen(big));
    char bigger[600];
    memset(bigger, 'P', sizeof bigger - 1); bigger[sizeof bigger - 1] = 0;
    tmp_put(SYS, "cache/gtaiv/dxvk-native.dxvk-cache", bigger);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(tmp_get(SYS, "cache/gtaiv/dxvk-native.dxvk-cache", buf, 2) > 0 && buf[0] == 'P');
    CHECK(fsize(SYS, "cache/gtaiv/dxvk-native.dxvk-cache") == (long long)strlen(bigger));
    /* real caches: a bigger player file gets the shipped entries it lacks and keeps its own; the next PLAY writes nothing */
    {
        unsigned char ship[12 + 2 * 124], own[12 + 3 * 224];
        size_t sn = dx_cache(ship, 100, 1, 2), on = dx_cache(own, 200, 7, 9), n = 0;
        char *got;
        CHECK(on > sn);
        snprintf(p, sizeof p, "%s/cache/vc/dxvk-native.dxvk-cache", FILES); CHECK(jk_fs_write_atomic(p, ship, sn) == 0);
        snprintf(p, sizeof p, "%s/dxvk-native.dxvk-cache", SYS); CHECK(jk_fs_write_atomic(p, own, on) == 0);
        CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
        got = jk_fs_read(p, 4096, &n);
        CHECK(got && n == sn + on - 12 && !memcmp(got, ship, sn) && !memcmp(got + sn, own + 12, on - 12));
        free(got);
        struct stat s1, s2;
        CHECK(stat(p, &s1) == 0 && jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0 && stat(p, &s2) == 0 && s1.st_ino == s2.st_ino);
        unlink(p);
    }
    jkiv_app_free(&a);
    /* no bench path in the engine set */
    snprintf(p, sizeof p, "%s/engines/std-38/engine.ini", FILES);
    CHECK(!file_has(p, "/data/Jk") && !file_has(p, "cachefrom"));
    snprintf(p, sizeof p, "%s/cache", FILES); tmp_rm_rf(p);
}

/* r14: the plugins a full VC Nextgen pack carries that stop the game on PS4 leave the game folder at PLAY (moved, never
 * deleted, journal), the message names them once, REMOVE JKIV PATCHES puts them back; IVTweaker / XLivelessAddon stay. */
static void set_aside_mods(void)
{
    JkivServices s = services();
    static JkivApp a;
    char why[300] = "", vc[400], iv[400], buf[128], p[800];
    snprintf(vc, sizeof vc, "%s/VC", ROOT);
    snprintf(iv, sizeof iv, "%s/GTAIV", ROOT);
    tmp_put(vc, "IVSDKDotNet.asi", "ivsdk\n");
    tmp_put(vc, "DSOUND.dll", "old asi loader\n");              /* r19: root, any letter case */
    tmp_put(vc, "IVLodLights.asi", "lod root\n");              /* r19: root */
    tmp_put(vc, "ScriptHook.dll", "root sh 2010\n");           /* root: not on the list, stays */
    tmp_put(vc, "discord_rpc.asi", "discord in root\n");        /* only plugins/ is listed: stays */
    tmp_put(vc, "plugins/IVSDKDotNet.asi", "ivsdk in plugins\n"); /* only the root one is listed: stays */
    tmp_put(vc, "plugins/IVLodLights.asi", "lod lights\n");      /* not on the list: stays */
    tmp_put(vc, "plugins/discord_rpc.asi", "discord one\n");
    tmp_put(vc, "plugins/ZMENUIV.ASI", "zmenu\n");                 /* any letter case */
    tmp_put(vc, "plugins/ScriptHook.dll", "plugins sh\n");
    tmp_put(vc, "plugins/IVTweaker.asi", "limit adjuster\n");      /* required: stays */
    tmp_put(vc, "plugins/XLivelessAddon.asi", "xliveless\n");      /* stays */
    tmp_put(vc, "IVSDKDotNet/scripts/a.ivsdk.dll", "script\n");    /* loaded only by the asi: stays */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK_EQ(a.m.g[JKIV_VC].set_aside, 0);
    /* PLAY: five move, the message names them, PLAY stops once */
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) != 0);
    CHECK(a.m.screen == JKS_MESSAGE && !strcmp(a.m.msg_head, JK_S_ASIDE_HEAD) && strstr(a.m.msg, "6 mods set aside (not supported on PS4)"));
    CHECK(strstr(a.m.msg, "IVSDKDotNet.asi") && strstr(a.m.msg, "discord_rpc.asi") && strstr(a.m.msg, "ZMENUIV.ASI"));
    CHECK(!tmp_exists(vc, "DSOUND.dll") && !tmp_exists(vc, "IVLodLights.asi"));
    CHECK(!tmp_exists(vc, "IVSDKDotNet.asi") && !tmp_exists(vc, "plugins/discord_rpc.asi")
          && !tmp_exists(vc, "plugins/ZMENUIV.ASI") && !tmp_exists(vc, "plugins/ScriptHook.dll"));
    CHECK(tmp_exists(vc, "ScriptHook.dll") && tmp_exists(vc, "discord_rpc.asi") && tmp_exists(vc, "plugins/IVSDKDotNet.asi")
          && tmp_exists(vc, "plugins/IVLodLights.asi"));
    CHECK(tmp_exists(vc, "plugins/IVTweaker.asi") && tmp_exists(vc, "plugins/XLivelessAddon.asi") && tmp_exists(vc, "IVSDKDotNet/scripts/a.ivsdk.dll"));
    snprintf(p, sizeof p, "%s/backup/vc/set-aside/IVSDKDotNet.asi", SYS);
    CHECK(file_is(p, "ivsdk\n"));
    snprintf(p, sizeof p, "%s/backup/vc/set-aside/plugins/ScriptHook.dll", SYS);
    CHECK(file_is(p, "plugins sh\n"));
    snprintf(p, sizeof p, "%s/backup/vc/set-aside/plugins/ZMENUIV.ASI", SYS);
    CHECK(file_is(p, "zmenu\n"));
    snprintf(p, sizeof p, "%s/games/vc/set-aside.txt", SYS);
    CHECK(file_has(p, "aside\tplugins/discord_rpc.asi\tbackup/vc/set-aside/plugins/discord_rpc.asi\n"));
    snprintf(p, sizeof p, "%s/backup/vc/set-aside/DSOUND.dll", SYS);
    CHECK(file_is(p, "old asi loader\n"));
    CHECK_EQ(a.m.g[JKIV_VC].set_aside, 6);
    /* the next PLAY starts: nothing left to move (idempotent) */
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0 && a.dec.start == 1);
    CHECK_EQ(jkiv_app_set_aside(&a, JKIV_VC, buf, sizeof buf), 0);
    /* the player copies one in again: it goes aside as .2, the first copy is not overwritten */
    tmp_put(vc, "plugins/discord_rpc.asi", "discord two\n");
    CHECK_EQ(jkiv_app_set_aside(&a, JKIV_VC, buf, sizeof buf), 1);
    CHECK(!strcmp(buf, "discord_rpc.asi"));
    snprintf(p, sizeof p, "%s/backup/vc/set-aside/plugins/discord_rpc.asi.2", SYS);
    CHECK(file_is(p, "discord two\n"));
    snprintf(p, sizeof p, "%s/backup/vc/set-aside/plugins/discord_rpc.asi", SYS);
    CHECK(file_is(p, "discord one\n"));
    CHECK_EQ(a.m.g[JKIV_VC].set_aside, 7);
    /* GTA IV gets the same rule */
    tmp_put(iv, "plugins/V-Handling.asi", "vh\n");
    CHECK_EQ(jkiv_app_set_aside(&a, JKIV_GTAIV, buf, sizeof buf), 1);
    CHECK(!tmp_exists(iv, "plugins/V-Handling.asi"));
    CHECK_EQ(jkiv_app_restore_set_aside(&a, JKIV_GTAIV), 1);
    CHECK(tmp_exists(iv, "plugins/V-Handling.asi"));
    snprintf(p, sizeof p, "%s/games/gtaiv/set-aside.txt", SYS);
    CHECK(!jk_fs_exists(p));
    snprintf(p, sizeof p, "%s/plugins/V-Handling.asi", iv);
    unlink(p);
    /* REMOVE JKIV PATCHES: every path back where it was; a path holding a file again keeps the second copy aside */
    CHECK(jkiv_app_remove_changes(&a, JKIV_VC) >= 6);
    CHECK(tmp_exists(vc, "DSOUND.dll") && tmp_exists(vc, "IVLodLights.asi"));
    CHECK(tmp_exists(vc, "IVSDKDotNet.asi") && tmp_exists(vc, "plugins/ZMENUIV.ASI")
          && tmp_exists(vc, "plugins/ScriptHook.dll"));
    snprintf(p, sizeof p, "%s/plugins/discord_rpc.asi", vc);
    CHECK(file_is(p, "discord one\n"));
    snprintf(p, sizeof p, "%s/backup/vc/set-aside/plugins/discord_rpc.asi.2", SYS);
    CHECK(file_is(p, "discord two\n"));
    snprintf(p, sizeof p, "%s/games/vc/set-aside.txt", SYS);
    CHECK(file_has(p, "discord_rpc.asi.2") && !file_has(p, "ZMENUIV"));
    CHECK_EQ(a.m.g[JKIV_VC].set_aside, 1);
    CHECK(strstr(a.m.msg, "taken out"));
    jkiv_app_free(&a);
    /* clean up for the later tests */
    char cmd[2400];
    snprintf(cmd, sizeof cmd, "cd '%s' && rm -rf IVSDKDotNet.asi DSOUND.dll IVLodLights.asi ScriptHook.dll discord_rpc.asi plugins/IVSDKDotNet.asi plugins/IVLodLights.asi IVSDKDotNet plugins/discord_rpc.asi plugins/ZMENUIV.ASI "
             "plugins/ScriptHook.dll plugins/IVTweaker.asi plugins/XLivelessAddon.asi '%s/backup/vc/set-aside' '%s/games/vc/set-aside.txt'", vc, SYS, SYS);
    CHECK(system(cmd) == 0);
}

/* r12 (owner): your own saves. /data/JKIV/Import/<GTAIV|VC> is made at start; at PLAY every SGTA* file there goes
 * to the folder that holds the game's newest save (GTA IV: the prefix AppData; VC with XLivelessAddon
 * CustomSavePath: the game folder), a different file there is backed up first, the import copy is removed and the
 * launcher says "Imported N saves". No save folder yet: the files wait and PLAY goes on. */
static void save_import(void)
{
    JkivServices s = services();
    static JkivApp a;
    char why[300] = "", p[700], buf[256];
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(tmp_exists(ROOT, "Import/GTAIV") && tmp_exists(ROOT, "Import/VC"));
    char cmd[1200];                                    /* earlier tests left a save: start from none */
    snprintf(cmd, sizeof cmd, "rm -rf '%s/prefixes/gtaiv/drive_c/users/jkivhost/AppData' '%s/prefixes/vc/drive_c/users/jkivhost/AppData'", SYS, SYS);
    CHECK(system(cmd) == 0);
    /* nothing waiting: 0, PLAY as before */
    CHECK(jkiv_app_import_saves(&a, JKIV_GTAIV) == 0);
    /* GTA IV: no save yet -> the files wait */
    tmp_put(ROOT, "Import/GTAIV/SGTA40001", "mine one\n");
    tmp_put(ROOT, "Import/GTAIV/readme.txt", "not a save\n");
    CHECK(jkiv_app_import_saves(&a, JKIV_GTAIV) == -2);
    CHECK(tmp_exists(ROOT, "Import/GTAIV/SGTA40001"));
    /* PLAY says once how to get a save folder, the next PLAY goes on */
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) != 0 && a.m.screen == JKS_MESSAGE && strstr(a.m.msg, "Save once in the game first"));
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && tmp_exists(ROOT, "Import/GTAIV/SGTA40001"));
    CHECK(strstr(JK_S_IMPORT_FAIL, "backup") && !strstr(JK_S_IMPORT_FAIL, "nothing was overwritten"));
    /* after a first save in the game: in, the older one backed up, the import copy gone */
    const char *SD = "prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_0123456789abcdef";
    snprintf(p, sizeof p, "%s/SGTA40001", SD);
    tmp_put(SYS, p, "game save one\n");
    tmp_put(ROOT, "Import/GTAIV/sub/sgta40002", "mine two\n");
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_import_saves(&a, JKIV_GTAIV) == 2);
    CHECK(a.m.screen == JKS_MESSAGE && strstr(a.m.msg, "Imported 2 saves"));
    CHECK(tmp_get(SYS, p, buf, sizeof buf) > 0 && !strcmp(buf, "mine one\n"));
    snprintf(p, sizeof p, "%s/sgta40002", SD);
    CHECK(tmp_get(SYS, p, buf, sizeof buf) > 0 && !strcmp(buf, "mine two\n"));
    CHECK(!tmp_exists(ROOT, "Import/GTAIV/SGTA40001") && !tmp_exists(ROOT, "Import/GTAIV/sub/sgta40002"));
    CHECK(tmp_exists(ROOT, "Import/GTAIV/readme.txt"));
    CHECK(tmp_get(SYS, "backup/gtaiv/nostamp/saves/SGTA40001", buf, sizeof buf) > 0 && !strcmp(buf, "game save one\n"));
    /* the same file again: nothing to back up, still counted, still removed */
    tmp_put(ROOT, "Import/GTAIV/SGTA40001", "mine one\n");
    CHECK(jkiv_app_import_saves(&a, JKIV_GTAIV) == 1 && !tmp_exists(ROOT, "Import/GTAIV/SGTA40001"));
    CHECK(!tmp_exists(SYS, "backup/gtaiv/nostamp-2/saves/SGTA40001"));
    /* VC: XLivelessAddon keeps saves in the game folder (CustomSavePath = "Profiles") */
    snprintf(p, sizeof p, "%s/VC", ROOT);
    tmp_put(p, "plugins/XLivelessAddon.ini", "[MAIN]\r\n\r\n\r\n; saves\r\nCustomSavePath = \"Profiles\"\r\nSkipIntro = 0\r\n");
    tmp_put(p, "Profiles/A1B2C3D4/savegames/SGTA40003", "vc game save\n");
    tmp_put(ROOT, "Import/VC/SGTA40001", "vc mine\n");
    CHECK(jkiv_app_import_saves(&a, JKIV_VC) == 1);
    CHECK(tmp_get(p, "Profiles/A1B2C3D4/savegames/SGTA40001", buf, sizeof buf) > 0 && !strcmp(buf, "vc mine\n"));
    CHECK(!tmp_exists(SYS, "prefixes/vc/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/SGTA40001"));
    /* PLAY imports first and stops on the message; the next PLAY starts */
    tmp_put(ROOT, "Import/GTAIV/SGTA40004", "mine four\n");
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) != 0 && a.m.screen == JKS_MESSAGE && strstr(a.m.msg, "Imported 1 save"));
    CHECK(strstr(a.m.msg, "Imported 1 saves") == NULL);
    a.m.screen = JKS_HOME;
    tmp_put(SYS, "prefixes/gtaiv/pw_fastwait", "1\n");                 /* left by r11: r12's PLAY takes it away */
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(!tmp_exists(SYS, "prefixes/gtaiv/pw_fastwait") && tmp_exists(SYS, "prefixes/gtaiv/pw_decommit_keep"));
    snprintf(p, sizeof p, "%s/VC/plugins/XLivelessAddon.ini", ROOT);
    unlink(p);
    jkiv_app_free(&a);
}

/* RE-PATCH (owner, r12; code name repair): re-apply JKIV patches, fresh Wine setup (saves carried over),
 * remove JKIV's changes from the game folder; every action behind a confirm */
static void repair_section(void)
{
    JkivServices s = services();
    static JkivApp a;
    char why[300] = "", p[600], buf[256], cmd2[700];
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    a.m.g[0].fps60 = 1;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);   /* installed */
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].installed == JKIV_INST_OK);
    /* 1 repair: a damaged vcfast.asi and client are put back from the package */
    snprintf(p, sizeof p, "%s/GTAIV", ROOT);
    tmp_put(p, "vcfast.asi", "broken\n");
    tmp_put(SYS, "prefixes/gtaiv/drive_c/windows/syswow64/d3d9.dll", "broken\n");
    CHECK(jkiv_app_repair(&a, JKIV_GTAIV) == 2);
    CHECK(strstr(a.m.msg, "vcfast.asi") && strstr(a.m.msg, "d3d9.dll"));
    snprintf(p, sizeof p, "%s/GTAIV/vcfast.asi", ROOT);
    CHECK(file_is(p, "vcfast iv stand-in\n"));
    snprintf(p, sizeof p, "%s/prefixes/gtaiv/drive_c/windows/syswow64/d3d9.dll", SYS);
    CHECK(file_is(p, "client 8b6ab5d1 stand-in\n"));
    CHECK(jkiv_app_repair(&a, JKIV_GTAIV) == 0 && strstr(a.m.msg, "in place"));
    /* 2 fresh Wine setup: a fresh seed, the saves carried over, the client placed again */
    tmp_put(SYS, "prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_1/SGTA40001", "save\n");
    tmp_put(SYS, "prefixes/gtaiv/junk.txt", "junk\n");
    tmp_put(SYS, "prefixes/gtaiv.old-rebuild-older/drive_c/x.txt", "old\n");    /* an older FRESH SETUP: goes */
    tmp_put(T, "outside/keep.txt", "outside\n");                               /* a link out of it is not followed */
    snprintf(p, sizeof p, "%s/outside", T);
    { char l[700]; snprintf(l, sizeof l, "%s/prefixes/gtaiv.old-rebuild-older/z:", SYS); CHECK(symlink(p, l) == 0); }
    CHECK(jkiv_app_rebuild_prefix(&a, JKIV_GTAIV) == 0);
    CHECK(!tmp_exists(SYS, "prefixes/gtaiv.old-rebuild-older") && tmp_exists(SYS, "prefixes/gtaiv.old-rebuild-nostamp/junk.txt"));
    CHECK(tmp_exists(T, "outside/keep.txt"));
    CHECK(tmp_get(SYS, "prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_1/SGTA40001", buf, sizeof buf) > 0
          && !strcmp(buf, "save\n"));
    CHECK(!tmp_exists(SYS, "prefixes/gtaiv/junk.txt"));
    snprintf(p, sizeof p, "%s/prefixes/gtaiv/drive_c/windows/syswow64/d3d9.dll", SYS);
    CHECK(file_is(p, "client 8b6ab5d1 stand-in\n"));
    CHECK(strstr(a.m.msg, "saves") != NULL);
    /* again: the previous aside is the older one now and goes, the newest stays */
    CHECK(jkiv_app_rebuild_prefix(&a, JKIV_GTAIV) == 0);
    CHECK(!tmp_exists(SYS, "prefixes/gtaiv.old-rebuild-nostamp/junk.txt") && tmp_exists(SYS, "prefixes/gtaiv.old-rebuild-nostamp.2"));
    CHECK(tmp_get(SYS, "prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_1/SGTA40001", buf, sizeof buf) > 0
          && !strcmp(buf, "save\n"));
    /* no game: nothing moves */
    a.m.g[1].exe.state = JKIV_EXE_NONE;
    tmp_put(SYS, "prefixes/vc/stay.txt", "s\n");
    CHECK(jkiv_app_rebuild_prefix(&a, JKIV_VC) != 0 && strstr(a.m.msg, "GAME FOLDER") && tmp_exists(SYS, "prefixes/vc/stay.txt"));
    a.m.g[1].exe.state = JKIV_EXE_OK;
    /* 3 remove JKIV's patches: the player's own vcfast.asi is back, JKIV's record is gone */
    snprintf(p, sizeof p, "%s/games/gtaiv/install.txt", SYS);
    unlink(p);                                         /* a clean start: the player's own asi, then JKIV's setup */
    snprintf(p, sizeof p, "%s/GTAIV", ROOT);
    tmp_put(p, "vcfast.asi", "the player's own asi\n");
    tmp_put(p, "plugins/GTAIV.EFLC.FusionFix.cfg", "[MAIN]\r\nGraphicsAPI = 1\r\n[FRAMELIMIT]\r\nFpsLimitPreset = 7\r\n");
    snprintf(cmd2, sizeof cmd2, "rm -rf '%s/backup/gtaiv/fusionfix-cfg'", SYS);
    CHECK(system(cmd2) == 0);
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].installed != JKIV_INST_OK);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    snprintf(p, sizeof p, "%s/GTAIV/vcfast.asi", ROOT);
    CHECK(file_is(p, "vcfast iv stand-in\n"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 1);
    snprintf(p, sizeof p, "%s/GTAIV/vcfast.asi", ROOT);
    CHECK(file_is(p, "the player's own asi\n"));
    snprintf(p, sizeof p, "%s/GTAIV/plugins/GTAIV.EFLC.FusionFix.cfg", ROOT);   /* the player's FusionFix settings back */
    CHECK(file_has(p, "FpsLimitPreset = 7") && file_has(p, "GraphicsAPI = 1"));
    CHECK(!tmp_exists(SYS, "backup/gtaiv/fusionfix-cfg/plugins/GTAIV.EFLC.FusionFix.cfg"));
    CHECK(!tmp_exists(SYS, "games/gtaiv/install.txt"));
    CHECK(a.m.g[0].installed == JKIV_INST_NONE);
    /* the owner's wording: RE-PATCH, never "REPAIR" on screen */
    CHECK(!strcmp(JK_S_SET_REPAIR, "RE-PATCH") && !strcmp(JK_S_REP_HEAD, "RE-PATCH"));
    CHECK(!strcmp(JK_S_REP_FILES, "RE-APPLY JKIV PATCHES") && !strcmp(JK_S_REP_REBUILD, "FRESH WINE SETUP"));
    CHECK(!strcmp(JK_S_REP_REMOVE, "REMOVE JKIV PATCHES") && JKIV_REP_COUNT == 3);
    CHECK(!strcmp(JK_S_REP_HINT_REBUILD, "New Wine setup for this game if it won't start or acts strange. Saves are kept."));
    CHECK(strstr(a.m.msg, "REPAIR") == NULL && strstr(a.m.msg, "Repair") == NULL);
    /* the screen: SETTINGS > RE-PATCH, every action asks first; circle says no */
    a.m.screen = JKS_SETTINGS; a.m.set_focus = JKIV_SET_REPAIR;
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(a.m.screen == JKS_REPAIR && a.m.repair_focus == 0 && a.m.repair_confirm == 0);
    jkiv_app_press(&a, JK_PAD_DOWN);
    CHECK(a.m.repair_focus == JKIV_REP_REBUILD);
    tmp_put(SYS, "prefixes/gtaiv/keep.txt", "k\n");
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(a.m.repair_confirm == 1);
    jkiv_app_press(&a, JK_PAD_CIRCLE);                 /* no: the prefix stays as it is */
    CHECK(a.m.repair_confirm == 0 && a.m.screen == JKS_REPAIR && tmp_exists(SYS, "prefixes/gtaiv/keep.txt"));
    jkiv_app_press(&a, JK_PAD_DOWN);
    CHECK(a.m.repair_focus == JKIV_REP_REMOVE);
    jkiv_app_press(&a, JK_PAD_CROSS);
    jkiv_app_press(&a, JK_PAD_CROSS);                  /* yes: nothing of JKIV's left in the folder */
    CHECK(a.m.repair_confirm == 0 && a.m.screen == JKS_MESSAGE && strstr(a.m.msg, "no patches"));
    a.m.screen = JKS_REPAIR;
    jkiv_app_press(&a, JK_PAD_DOWN);
    CHECK(a.m.repair_focus == JKIV_REP_FILES);         /* three rows: wraps to the top */
    jkiv_app_free(&a);
    /* put the fixture's GTA IV back as the later tests expect (installed again at their PLAY) */
}

/* r11 (owner): a full HELP of 8 pages; every page's text and folder tree fit above the footer and inside X1 */
static void help_pages_fit(void)
{
    CHECK(jkiv_help_pages() == 8);
    for (int p = 0; p < jkiv_help_pages(); p++) {
        int bottom = 0, right = 0;
        CHECK(jkiv_help_fit(p, &bottom, &right) == 0);
        CHECK(bottom > 300 && bottom <= JK_H - 110);
        CHECK(right <= 1800);
    }
    CHECK(jkiv_help_fit(8, NULL, NULL) < 0);
    /* paging wraps over all 8 */
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    a.m.screen = JKS_HELP; a.m.help_page = 7;
    jkiv_app_press(&a, JK_PAD_RIGHT);
    CHECK(a.m.help_page == 0);
    jkiv_app_press(&a, JK_PAD_LEFT);
    CHECK(a.m.help_page == 7);
    jkiv_app_free(&a);
}

/* r21: up to 96 values a list; every one of them reaches user.reg, the old ones go, and one too many stops PLAY */
static int reg_count(const char *reg, const char *prefix)
{
    int n = 0;
    for (const char *p = reg; (p = strstr(p, prefix)); p++) n++;
    return n;
}

static void many_engine_values(void)
{
    static const char *const R21[] = { "VCFAST_INPUTFREE=md", "VCFAST_SEMFREE=1", "VCFAST_SIMPLEX=1", "VCFAST_FFLIGHTS=1", "VCFAST_PAIRFAST=15",
                                       "VCFAST_PTXK=1", "VCFAST_AUDLOCK=1", "VCFAST_DLEND=1", "VCFAST_SCOAES=1", "VCFAST_SIMDT=vqs",
                                       "DXVK_PS4_NATIVE_AFRAME_INLINE=1", NULL };
    char ini[500], pdir[500], regp[600], why[300] = "", nv[80];
    static char text[1 << 16];
    snprintf(ini, sizeof ini, "%s/engines/std-38/engine.ini", FILES);
    size_t len = 0, rl = 0;
    char *orig = jk_fs_read(ini, 1 << 20, &len), *reg;
    CHECK(orig != NULL);
    if (!orig) return;
    JkivEngine e;
    static JkivCompose c;
    char set[400];
    snprintf(set, sizeof set, "%s/engines/std-38", FILES);
    /* the count with every R21 knob and every switch on: both games fit */
    for (int g = 0; g < 2; g++) {
        size_t n = (size_t)snprintf(text, sizeof text, "%s\n[tier.%s]\n", orig, g ? "vc" : "gtaiv");
        for (const char *const *k = R21; *k; k++) n += (size_t)snprintf(text + n, sizeof text - n, "env = %s\n", *k);
        CHECK(jk_fs_write_atomic(ini, text, n) == 0 && jkiv_engine_load(set, &e, why, sizeof why) == 0);
        JkivComposeIn in = { g ? "vc" : "gtaiv", 1, 1, 1, 1, "/data/JKIV/System", "/data/JKIV/Logs", 1 };
        CHECK(jkiv_compose(&e, &in, &c, why, sizeof why) == 0 && c.nenv <= JKIV_KV_MAX);
        printf("     %s with the R21 knobs, logs, cheats: %d of %d values, engine.ini %d of %d lines\n", in.game, c.nenv, JKIV_KV_MAX, e.n, JKIV_ENG_MAX_LINES);
        jkiv_engine_free(&e);
    }
    /* [tier.<g>.fps60]: after [fps60], for that game's 1.0.8.0 only; another exe keeps the common pacer. The set has none: both are added here */
    size_t tn = (size_t)snprintf(text, sizeof text, "%s\n[tier.vc.fps60]\nsenv = DXVK_PS4_PACE=60p/4000/12/2/4/5000\nenv = VCFAST_SIMDT=vqs\n[tier.gtaiv.fps60]\nsenv = DXVK_PS4_PACE=60p/4000/12/2/4/5000\nenv = VCFAST_SIMDT=vqs\n", orig);
    CHECK(jk_fs_write_atomic(ini, text, tn) == 0 && jkiv_engine_load(set, &e, why, sizeof why) == 0);
    for (int m = 0; m < 4; m++) {
        JkivComposeIn in = { m & 1 ? "vc" : "gtaiv", m >> 1, 1, 0, 0, "/data/JKIV/System", "/data/JKIV/Logs", 0 };
        CHECK(jkiv_compose(&e, &in, &c, why, sizeof why) == 0);
        int simdt = 0;
        for (int i = 0; i < c.nenv; i++) simdt += !strcmp(c.env[i].name, "VCFAST_SIMDT");
        CHECK((strstr(c.server_env, "PACE=60p/4000") != NULL) == (m >= 2) && (strstr(c.server_env, "PACE=60v/4000") != NULL) == (m < 2) && simdt == (m >= 2));
    }
    jkiv_engine_free(&e);
    /* PLAY with 64, 65, 96 values: all in user.reg, once, and the r20 values that are not in the set any more are gone */
    snprintf(pdir, sizeof pdir, "%s/prefixes/vc", SYS);
    snprintf(regp, sizeof regp, "%s/user.reg", pdir);
    CHECK(jkiv_engine_load(set, &e, why, sizeof why) == 0);
    jkiv_engine_free(&e);
    CHECK(jk_fs_write_atomic(ini, orig, len) == 0);
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    jkiv_app_free(&a);
    reg = jk_fs_read(regp, 1 << 22, &rl);
    CHECK(reg != NULL);
    int base = reg ? reg_count(reg, "\n\"DXVK_") + reg_count(reg, "\n\"VCFAST_") : 0;   /* r20's own set */
    int keep = reg ? reg_count(reg, "\n\"TEMP\"") : 0;
    CHECK(base > 40 && base < 64 && keep == 1);
    free(reg);
    static const int WANT[] = { 64, 65, 96, 97, 130, 0 };
    for (const int *w = WANT; *w; w++) {
        JkivKV old[2] = { { "VCFAST_OLD_R20", "1" }, { "DXVK_PS4_OLD_R20", "Z:\\old" } };
        size_t n = (size_t)snprintf(text, sizeof text, "%s\n[tier.vc]\n", orig);
        for (int i = 0; i < *w - base; i++) n += (size_t)snprintf(text + n, sizeof text - n, "env = VCFAST_T%03d=%0120d\n", i, i);
        CHECK(jk_fs_write_atomic(ini, text, n) == 0);
        CHECK(jkiv_reg_set_env(pdir, old, 2, why, sizeof why) >= 0);
        CHECK(jkiv_app_init(&a, &s, NULL) == 0);
        int rc = jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why);
        reg = jk_fs_read(regp, 1 << 22, &rl);
        CHECK(reg != NULL);
        if (!reg) { jkiv_app_free(&a); continue; }
        if (*w <= 96) {
            CHECK(rc == 0 && a.dec.start == 1);
            CHECK(reg_count(reg, "\n\"DXVK_") + reg_count(reg, "\n\"VCFAST_") == *w);
            CHECK(!strstr(reg, "OLD_R20") && reg_count(reg, "\n\"TEMP\"") == 1);
            for (int i = 0; i < *w - base; i++) { snprintf(nv, sizeof nv, "\n\"VCFAST_T%03d\"=\"", i); CHECK(reg_count(reg, nv) == 1); }
        } else {
            CHECK(rc != 0 && a.dec.start == 0 && !strcmp(a.m.msg_head, "E402") && a.m.msg_bad);
            CHECK(strstr(a.m.msg, "too many engine values, no room for "));
            CHECK(strstr(reg, "VCFAST_OLD_R20") && !strstr(reg, "VCFAST_T000"));   /* stopped before anything was written */
        }
        free(reg);
        jkiv_app_free(&a);
    }
    /* radvg.env: 64, 96 lines all there, 97 stops */
    for (int k = 0; k < 2; k++) {
        size_t n = (size_t)snprintf(text, sizeof text, "%s\n[tier.vc]\n", orig);
        for (int i = 0; i < (k ? 97 : 90); i++) n += (size_t)snprintf(text + n, sizeof text - n, "radv = MESA_T%03d=%0120d\n", i, i);
        CHECK(jk_fs_write_atomic(ini, text, n) == 0 && jkiv_app_init(&a, &s, NULL) == 0);
        int rc = jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why);
        CHECK(k ? rc != 0 : rc == 0);
        snprintf(nv, sizeof nv, "MESA_T089=");
        char rp[600];
        snprintf(rp, sizeof rp, "%s/radvg.env", SYS);
        CHECK(file_has(rp, nv));
        jkiv_app_free(&a);
    }
    CHECK(jk_fs_write_atomic(ini, orig, len) == 0);
    free(orig);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    jkiv_app_free(&a);
}

/* r21: registry files destroyed by a power cut or a kernel panic are put back at PLAY; healthy ones are never touched */
static long long mtime_ns(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 ? (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec + (long long)st.st_ino * 7 : -1;
}

static void registry_repair(void)
{
    static const char *const NAME[3] = { "system.reg", "user.reg", "userdef.reg" };
    const char *const SEED[3] = { SREG[0], REG, SREG[1] };
    static const char *const G[2] = { "gtaiv", "vc" };
    JkivServices s = services();
    static JkivApp a;
    char why[300] = "", pdir[500], p[600], b[700];
    for (int g = 0; g < 2; g++) {
        snprintf(pdir, sizeof pdir, "%s/prefixes/%s", SYS, G[g]);
        CHECK(jkiv_app_init(&a, &s, NULL) == 0);
        for (int i = 0; i < 4 && jkiv_app_prepare_play(&a, g, why, sizeof why) != 0; i++) { }
        CHECK(a.dec.start == 1);
        /* healthy: grown by the game, a last line without its newline, a missing final value: only read */
        for (int f = 0; f < 3; f++) {
            size_t len = 0;
            snprintf(p, sizeof p, "%s/%s", pdir, NAME[f]);
            char *d = jk_fs_read(p, 1 << 20, &len);
            CHECK(d != NULL);
            if (!d) continue;
            static const char *const MORE[] = { "\n[Game] 1\n\"K\"=\"v\"\n", "\n[Game] 1\n\"K\"=\"v\\\\\"", "\n[Game] 1\n\"K\"=dword:0000000f", NULL };
            for (int m = 0; MORE[m]; m++) {
                char *t = malloc(len + 80);
                memcpy(t, d, len);
                size_t n = len + (size_t)sprintf(t + len, "%s", MORE[m]);
                CHECK(jk_fs_write_atomic(p, t, n) == 0);
                long long was = mtime_ns(p);
                a.dec.start = 0;
                CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && a.dec.start == 1);
                size_t n2 = 0;
                char *t2 = jk_fs_read(p, 1 << 20, &n2);
                CHECK(t2 && n2 == n && !memcmp(t, t2, n) && mtime_ns(p) == was);
                free(t); free(t2);
            }
            CHECK(jk_fs_write_atomic(p, d, len) == 0);
            free(d);
        }
        snprintf(b, sizeof b, "%s/backup/%s/registry", SYS, G[g]);
        CHECK(!jk_fs_exists(b));
        /* damaged: missing, empty, zeros, cut in a line, cut to under half, a zeroed tail, another file's text; and disk full */
        for (int f = 0; f < 3; f++) {
            int kept = 0;
            for (int k = 0; k < 7; k++) {
                char bad[4096];
                snprintf(p, sizeof p, "%s/%s", pdir, NAME[f]);
                size_t len = 0, bn = 0;
                char *d = jk_fs_read(p, 1 << 20, &len);
                CHECK(d != NULL);
                if (!d) continue;
                static char zero[65536];
                const char *src = bad;
                if (k == 1) bn = 0;
                else if (k == 2) { src = zero; bn = len; }
                else if (k == 3) { bn = len - 3; src = d; }
                else if (k == 4) { bn = strlen(SEED[f]) / 3; src = d; }
                else if (k == 5) { memset(d + len - 20, 0, 20); src = d; bn = len; }
                else if (k == 6) { memset(d, 'x', 24); src = d; bn = len; }
                CHECK(bn <= sizeof zero);
                if (k == 0) CHECK(unlink(p) == 0); else put_bin(p, (const unsigned char *)src, bn);
                if (k == 2) {   /* full disk first: a clear stop, the damaged file still there, no copy left over */
                    for (int w = 0; w < 40; w++) {
                        a.dec.start = 0;
                        jk_fs_fail_after = w;
                        int rc = jkiv_app_prepare_play(&a, g, why, sizeof why);
                        jk_fs_fail_after = -1;
                        CHECK(rc != 0 && a.dec.start == 0);
                        if (!strcmp(a.m.msg_head, "E303")) {
                            CHECK(strstr(a.m.msg, NAME[f]) && strstr(a.m.msg, "Free some space"));
                            CHECK(jk_fs_size(p) == (long long)bn);
                            snprintf(b, sizeof b, "%s.jkseed-part", p);
                            CHECK(!jk_fs_exists(b));
                            break;
                        }
                        CHECK(w < 39 && jk_fs_size(p) == (long long)bn);
                    }
                }
                a.dec.start = 0;
                CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) != 0 && a.dec.start == 0);
                CHECK(!strcmp(a.m.msg_head, JK_S_REG_HEAD) && !a.m.msg_bad && strstr(a.m.msg, NAME[f]) && strstr(a.m.msg, "Press PLAY again"));
                if (k) {
                    snprintf(b, sizeof b, "%s/backup/%s/registry/%s.damaged-%d", SYS, G[g], NAME[f], ++kept);
                    size_t kn = 0;
                    char *kd = jk_fs_read(b, 1 << 20, &kn);
                    CHECK(kn == bn && (bn == 0 ? jk_fs_exists(b) : kd && !memcmp(kd, src, bn)));
                    free(kd);
                }
                if (f != 1) { size_t rn = 0; char *r = jk_fs_read(p, 1 << 20, &rn); CHECK(r && !strcmp(r, SEED[f])); free(r); }
                else CHECK(file_has(p, "WINE REGISTRY Version 2\n") && file_has(p, "\n\"DXVK_PS4_") && file_has(p, "\"TEMP\""));   /* our settings are in again */
                CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && a.dec.start == 1);
                if (f == 1) CHECK(file_has(p, "\n\"VCFAST_") && file_has(p, "\n\"DXVK_PS4_"));
                free(d);
            }
        }
        /* all three at once, as after the panic of 2026-11-26 */
        for (int f = 0; f < 3; f++) { snprintf(p, sizeof p, "%s/%s", pdir, NAME[f]); put_bin(p, (const unsigned char *)"", 0); }
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) != 0 && strstr(a.m.msg, "system.reg, user.reg, userdef.reg"));
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && a.dec.start == 1);
        /* a folder or a link in its place cannot be judged: left alone */
        snprintf(p, sizeof p, "%s/userdef.reg", pdir);
        CHECK(unlink(p) == 0 && symlink("/dev/null", p) == 0);
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0 && a.dec.start == 1);
        CHECK(unlink(p) == 0 && jkiv_app_prepare_play(&a, g, why, sizeof why) != 0 && jk_fs_size(p) == (long long)strlen(SREG[1]));
        jkiv_app_free(&a);
    }
    /* a cut in the launcher's own write of user.reg, at every write: the file is the old one or the new one, never less */
    snprintf(p, sizeof p, "%s/prefixes/vc/user.reg", SYS);
    snprintf(pdir, sizeof pdir, "%s/prefixes/vc", SYS);
    size_t l0 = 0;
    char *old = jk_fs_read(p, 1 << 20, &l0);
    JkivKV kv = { "VCFAST_CUT", "1" };
    jk_fs_fail_after = 0;
    CHECK(jkiv_reg_set_env(pdir, &kv, 1, why, sizeof why) < 0);
    jk_fs_fail_after = -1;
    CHECK(old && jk_fs_size(p) == (long long)l0 && !file_has(p, "VCFAST_CUT"));
    free(old);
}

/* fastwait: 0 in r12 (A2 off); one engine.ini line turns it on, a [game.<g>] line overrides [common] */
static void fastwait_switch(void)
{
    JkivEngine e;
    char set[400], why[300] = "";
    static JkivCompose c;
    snprintf(set, sizeof set, "%s/engines/std-38", FILES);
    CHECK(jkiv_engine_load(set, &e, why, sizeof why) == 0);
    JkivComposeIn in = { "gtaiv", 1, 0, 0, 0, "/data/JKIV/System", "/data/JKIV/Logs", 0 };
    CHECK(jkiv_compose(&e, &in, &c, why, sizeof why) == 0 && c.fastwait == 0);
    JkivEngine off = e;
    off.lines = calloc((size_t)e.n + 1, sizeof *off.lines);
    memcpy(off.lines, e.lines, sizeof *e.lines * (size_t)e.n);
    snprintf(off.lines[e.n].sec, 40, "common");
    snprintf(off.lines[e.n].key, 24, "fastwait");
    snprintf(off.lines[e.n].val, 320, "1");
    off.n = e.n + 1;
    CHECK(jkiv_compose(&off, &in, &c, why, sizeof why) == 0 && c.fastwait == 1);
    snprintf(off.lines[e.n].val, 320, "0");
    /* decommit_keep: 128 by default, 0 = off (the file goes), anything but a number 0..4096 is refused */
    CHECK(c.decommit_keep == 128);
    snprintf(off.lines[e.n].key, 24, "decommit_keep");
    CHECK(jkiv_compose(&off, &in, &c, why, sizeof why) == 0 && c.decommit_keep == 0 && c.fastwait == 0);
    snprintf(off.lines[e.n].val, 320, "12x");
    CHECK(jkiv_compose(&off, &in, &c, why, sizeof why) != 0 && strstr(why, "decommit_keep"));
    snprintf(off.lines[e.n].val, 320, "5000");
    CHECK(jkiv_compose(&off, &in, &c, why, sizeof why) != 0);
    CHECK(c.npenv <= 5);
    /* the per-game key: [game.gtaiv] fastwait = 1 overrides [common] 0 for GTA IV only */
    snprintf(off.lines[e.n].sec, 40, "game.gtaiv");
    snprintf(off.lines[e.n].key, 24, "fastwait");
    snprintf(off.lines[e.n].val, 320, "1");
    CHECK(jkiv_compose(&off, &in, &c, why, sizeof why) == 0 && c.fastwait == 1);   /* in = gtaiv */
    JkivComposeIn vin = in;
    vin.game = "vc";
    CHECK(jkiv_compose(&off, &vin, &c, why, sizeof why) == 0 && c.fastwait == 0 && c.decommit_keep == 128);
    CHECK(jkiv_compose(&e, &vin, &c, why, sizeof why) == 0 && c.fastwait == 0 && c.decommit_keep == 128);
    snprintf(off.lines[e.n].val, 320, "yes");                                     /* only 0 or 1 */
    CHECK(jkiv_compose(&off, &in, &c, why, sizeof why) != 0 && strstr(why, "fastwait"));
    free(off.lines);
    jkiv_engine_free(&e);
}

/* r11 (owner): "Up to 60 FPS" is the default; settings from before (fps60=0 without fpsv=2) move to 60 once,
 * a choice made after that is kept */
static void fps60_default_and_migration(void)
{
    JkivServices s = services();
    static JkivApp a;
    char p[600], buf[128];
    snprintf(p, sizeof p, "%s/games/gtaiv/settings.ini", SYS);
    unlink(p);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].fps60 == 1);                                  /* new install */
    jkiv_app_free(&a);
    tmp_put(SYS, "games/gtaiv/settings.ini", "fps60=0\nhud=1\n");  /* old default: migrated */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].fps60 == 1 && a.m.g[0].hud == 1);
    CHECK(tmp_get(SYS, "games/gtaiv/settings.ini", buf, sizeof buf) > 0 && strstr(buf, "fps60=1") && strstr(buf, "fpsv=2"));
    jkiv_app_free(&a);
    tmp_put(SYS, "games/gtaiv/settings.ini", "fps60=0\nhud=0\nfpsv=2\n");  /* r16 manual 30: r17 has one mode */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].fps60 == 1);
    CHECK(tmp_get(SYS, "games/gtaiv/settings.ini", buf, sizeof buf) > 0 && strstr(buf, "fps60=1"));
    /* the FRAME RATE row is gone: SETTINGS opens on the next row, and no key reaches the frame mode */
    a.m.screen = JKS_HOME; a.m.focus = JKIV_HOME_SETTINGS;
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(a.m.screen == JKS_SETTINGS && a.m.set_focus == JKIV_SET_HUD);
    a.m.set_focus = JKIV_SET_FPS;
    jkiv_app_press(&a, JK_PAD_LEFT);
    CHECK(a.m.g[0].fps60 == 1 && a.m.set_focus != JKIV_SET_FPS);
    for (int i = 0; i < 20; i++) { jkiv_app_press(&a, JK_PAD_DOWN); CHECK(a.m.set_focus != JKIV_SET_FPS); }
    jkiv_app_free(&a);
    unlink(p);
    CHECK(!strcmp(JK_S_FPS60, "Up to 60 FPS") && !strcmp(JK_S_FPS30, "30 FPS lock"));
}

/* r11: after a PLAY with logs on, the next start checks that the server wrote its log */
static void server_log_self_check(void)
{
    JkivServices s = services();
    static JkivApp a;
    char p[600];
    snprintf(p, sizeof p, "%s/state/logcheck.txt", SYS);
    tmp_put(SYS, "state/logcheck.txt", "gtaiv\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.server_log_missing == 1 && !jk_fs_exists(p));
    jkiv_app_free(&a);
    tmp_put(SYS, "state/logcheck.txt", "gtaiv\n");
    tmp_put(LOGS, "gtaiv/dxn_server.txt", "---- dxvknative log opened\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.server_log_missing == 0 && !jk_fs_exists(p));
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/gtaiv/dxn_server.txt", LOGS);
    unlink(p);
}

/* I7: no dev text for the player: ABOUT says the engine's plain name, E402 never shows the internal reason */
static void player_text_plain(void)
{
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(!strcmp(a.m.engine_name, "Standard (v38)") && a.m.ncomp == 0);
    /* r11 (review #5): About and the support bundle name the build and the engine set / seed checksums */
    char p[600], es[65], ss[65], want[200];
    snprintf(p, sizeof p, "%s/engines/std-38/engine.ini", FILES);
    CHECK(jk_fs_sha256(p, es, NULL) == 0);
    snprintf(p, sizeof p, "%s/seed/index.txt", FILES);
    CHECK(jk_fs_sha256(p, ss, NULL) == 0);
    snprintf(want, sizeof want, "engine set %.8s, seed %.8s", es, ss);
    CHECK(!strcmp(a.m.sums, want));
    CHECK(strstr(a.m.build_line, "JKIV 1.00") && strstr(a.m.build_line, want));
    a.eng_ok = 0;
    snprintf(a.eng_why, sizeof a.eng_why, "internal reason xyzzy");
    char why[300] = "";
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) < 0);
    CHECK(!strcmp(a.m.msg_head, "E402") && !strstr(a.m.msg, "xyzzy"));
    jkiv_app_free(&a);
}

/* r13: release.txt over <app>/eboot.bin + every file under jkiv-files (as make_pkg writes it), signed with the test key */
static void write_release(void)
{
    char app[400], cmd[2400], list[400], txt[600], sig[600];
    snprintf(app, sizeof app, "%s/app", T);
    tmp_put(app, "eboot.bin", "ELF eboot stand-in\n");
    snprintf(list, sizeof list, "%s/release-list", T);
    snprintf(txt, sizeof txt, "%s/release.txt", FILES);
    snprintf(sig, sizeof sig, "%s/release.sig", FILES);
    unlink(txt); unlink(sig);
    snprintf(cmd, sizeof cmd, "cd '%s' && { echo 'JKIV-RELEASE 1'; echo 'build JKIV 1.00 r13'; "
             "{ echo eboot.bin; find jkiv-files -type f | LC_ALL=C sort; } | while read -r f; do printf '%%s  %%s\\n' \"$(sha256sum \"$f\" | cut -c1-64)\" \"$f\"; done; } > '%s' && mv '%s' '%s'",
             app, list, list, txt);
    if (system(cmd) != 0) { fprintf(stderr, "release list failed\n"); exit(2); }
    sign_file(txt, sig);
}

static void release_badge(void)
{
    JkivServices s = services();
    s.release_pk = test_pk;
    static JkivApp a;
    static JkFrame f1, f2;
    static uint8_t p1[JK_W * JK_H * 4], p2[JK_W * JK_H * 4];
    f1 = (JkFrame){ p1, JK_W, JK_H, JK_W * 4 };
    f2 = (JkFrame){ p2, JK_W, JK_H, JK_W * 4 };
    tmp_put(FILES, "about/CREDITS.txt", "credits\n");
    /* green: signed, every file at its hash */
    write_release();
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK_EQ(a.m.release.state, JK_REL_OFFICIAL);
    CHECK(a.m.release.files > 5 && a.m.release.changed == 0);
    CHECK(a.m.release.version && !strcmp(a.m.release.version, "JKIV 1.00 r13"));
    /* the badge differs from an unofficial one; the internal build id (rNN) is never drawn */
    a.m.screen = JKS_HOME;
    jkiv_draw(&f1, &a.m);
    JkRelease keep = a.m.release;
    a.m.release.state = JK_REL_UNOFFICIAL;
    jkiv_draw(&f2, &a.m);
    CHECK(memcmp(p1, p2, sizeof p1) != 0);
    a.m.release = keep;
    for (JkivScreen sc = JKS_HOME; sc <= JKS_ABOUT; sc++) {
        a.m.screen = sc;
        a.m.build_id = "JKIV 1.00";
        jkiv_draw(&f1, &a.m);
        a.m.build_id = "JKIV 1.00 r13";
        jkiv_draw(&f2, &a.m);
        CHECK(memcmp(p1, p2, sizeof p1) == 0);
    }
    a.m.build_id = s.build_id;
    jkiv_app_free(&a);
    /* red: a file of the package changed after signing -> CHANGED FILES, PLAY still works */
    tmp_put(FILES, "about/CREDITS.txt", "credits, edited\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK_EQ(a.m.release.state, JK_REL_CHANGED);
    CHECK_EQ(a.m.release.changed, 1);
    char why[300] = "";
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && a.dec.start == 1);
    jkiv_app_free(&a);
    /* red: the engine's own file changed -> CHANGED FILES too */
    tmp_put(FILES, "about/CREDITS.txt", "credits\n");
    char p[600];
    snprintf(p, sizeof p, "%s/app/eboot.bin", T);
    tmp_put(T, "app/eboot.bin", "another eboot\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK_EQ(a.m.release.state, JK_REL_CHANGED);
    CHECK_EQ(a.m.release.changed, 1);
    jkiv_app_free(&a);
    /* red: a bad signature (list edited after signing) -> UNOFFICIAL with the reason */
    write_release();
    char txt[600];
    snprintf(txt, sizeof txt, "%s/release.txt", FILES);
    FILE *fp = fopen(txt, "ab");
    fputs("0000000000000000000000000000000000000000000000000000000000000000  jkiv-files/about/CREDITS.txt\n", fp);
    fclose(fp);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK_EQ(a.m.release.state, JK_REL_UNOFFICIAL);
    CHECK(a.m.release.reason != NULL);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && a.dec.start == 1);
    jkiv_app_free(&a);
    /* the real release key: a test-signed package is never official */
    write_release();
    s.release_pk = NULL;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK_EQ(a.m.release.state, JK_REL_UNOFFICIAL);
    jkiv_app_free(&a);
    /* no signature: UNOFFICIAL, no reason ("No signature was found") */
    snprintf(p, sizeof p, "%s/release.sig", FILES);
    unlink(p);
    s.release_pk = test_pk;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK_EQ(a.m.release.state, JK_REL_UNOFFICIAL);
    CHECK(a.m.release.reason == NULL);
    jkiv_app_free(&a);
    unlink(txt);
}

static void goldens(void)
{
    JkivServices s = services();
    static JkivApp a;
    static JkFrame f;
    static uint8_t px[JK_W * JK_H * 4];
    f = (JkFrame){ px, JK_W, JK_H, JK_W * 4 };
    CHECK(jkiv_app_init(&a, &s, &f) == 0);
    char dir[400], p[600];
    snprintf(dir, sizeof dir, "%s/build/golden", JK_ROOT_DIR);
    mkdir(dir, 0755);
    struct { JkivScreen s; int active; const char *name; } shots[] = {
        { JKS_HOME, 0, "home-gtaiv" }, { JKS_HOME, 1, "home-vc" }, { JKS_SETTINGS, 0, "settings" }, { JKS_LOGS, 0, "logs" },
        { JKS_FF, 0, "fusionfix" }, { JKS_FOLDER, 1, "folder-vc" }, { JKS_ABOUT, 0, "about" }, { JKS_HELP, 0, "help" },
        { JKS_FAILED, 1, "failed" }, { JKS_SETUP, 0, "setup" }, { JKS_MESSAGE, 0, "message" },
    };
    a.m.prog_done = 40; a.m.prog_total = 100;
    snprintf(a.m.prog_what, sizeof a.m.prog_what, "GTA IV");
    snprintf(a.m.msg_head, sizeof a.m.msg_head, "E210");
    snprintf(a.m.msg, sizeof a.m.msg, "Vice City Nextgen is not complete yet: the ASI loader (xlive.dll) is missing in /data/JKIV/VC.");
    a.m.msg_bad = 1;
    a.m.failed_game = 1;
    a.m.failure = "The game stopped before its first picture.";
    for (size_t i = 0; i < sizeof shots / sizeof shots[0]; i++) {
        a.m.screen = shots[i].s;
        a.m.active = shots[i].active;
        jkiv_draw(&f, &a.m);
        snprintf(p, sizeof p, "%s/%s.png", dir, shots[i].name);
        CHECK(jk_png_write(p, &f) == 0);
    }
    /* r12 art previews (owner picks a look): JK_ART_PREVIEW=<dir> writes home/settings per style */
    const char *pv = getenv("JK_ART_PREVIEW");
    if (pv && *pv) {
        static const char *const SN[] = { "1-neon-rain", "2-sunset-coast" };
        for (int st = 1; st <= 2; st++) {
            jk_art_set_style(st);
            static const struct { JkivScreen s; int active; const char *n; } V[] = {
                { JKS_HOME, 0, "home-gtaiv" }, { JKS_HOME, 1, "home-vc" }, { JKS_SETTINGS, 0, "settings" } };
            for (size_t k = 0; k < 3; k++) {
                a.m.screen = V[k].s; a.m.active = V[k].active;
                jkiv_draw(&f, &a.m);
                snprintf(p, sizeof p, "%s/%s-%s.png", pv, SN[st - 1], V[k].n);
                CHECK(jk_png_write(p, &f) == 0);
            }
        }
        jk_art_set_style(1);
        a.m.screen = JKS_REPAIR; a.m.repair_focus = 0; a.m.repair_confirm = 0;
        jkiv_draw(&f, &a.m);
        snprintf(p, sizeof p, "%s/repair.png", pv);
        CHECK(jk_png_write(p, &f) == 0);
        a.m.repair_focus = JKIV_REP_REBUILD; a.m.repair_confirm = 1;
        jkiv_draw(&f, &a.m);
        snprintf(p, sizeof p, "%s/repair-confirm.png", pv);
        CHECK(jk_png_write(p, &f) == 0);
        a.m.repair_confirm = 0;
        /* r13: About in the three release states */
        static const struct { JkReleaseState st; int changed; const char *n; } R[] = {
            { JK_REL_OFFICIAL, 0, "about-official" }, { JK_REL_CHANGED, 2, "about-changed" }, { JK_REL_UNOFFICIAL, 0, "about-unofficial" } };
        JkRelease keep = a.m.release;
        for (size_t k = 0; k < 3; k++) {
            a.m.release = (JkRelease){ R[k].st, "JKIV 1.00 r13", R[k].st ? "JKIV release key" : NULL, "AC6DB37B", NULL, R[k].changed, 1700 };
            a.m.screen = JKS_ABOUT;
            jkiv_draw(&f, &a.m);
            snprintf(p, sizeof p, "%s/%s.png", pv, R[k].n);
            CHECK(jk_png_write(p, &f) == 0);
        }
        a.m.screen = JKS_FOLDER; a.m.active = 1; a.m.g[1].set_aside = 6;
        jkiv_draw(&f, &a.m);
        snprintf(p, sizeof p, "%s/folder-vc-set-aside.png", pv);
        CHECK(jk_png_write(p, &f) == 0);
        a.m.g[1].set_aside = 0;
        a.m.screen = JKS_MESSAGE; a.m.msg_bad = 0;
        snprintf(a.m.msg_head, sizeof a.m.msg_head, "%s", JK_S_ASIDE_HEAD);
        snprintf(a.m.msg, sizeof a.m.msg, JK_S_ASIDE_MSG, 10, "s", "IVSDKDotNet.asi, discord_rpc.asi, libssp-0.dll, ZMenuIV.asi, GTAIV.XboxRainDroplets.asi, "
                 "VolumetricLights.asi, V-Handling.asi, ScriptHook.dll, ScriptHookHook.dll, bass.dll", "vc");
        jkiv_draw(&f, &a.m);
        snprintf(p, sizeof p, "%s/message-set-aside.png", pv);
        CHECK(jk_png_write(p, &f) == 0);
        a.m.screen = JKS_HOME; a.m.active = 0;
        a.m.release.state = JK_REL_OFFICIAL;
        jkiv_draw(&f, &a.m);
        snprintf(p, sizeof p, "%s/home-official.png", pv);
        CHECK(jk_png_write(p, &f) == 0);
        a.m.release = keep;
        a.m.screen = JKS_HELP;
        for (int hp = 0; hp < jkiv_help_pages(); hp++) {
            a.m.help_page = hp;
            jkiv_draw(&f, &a.m);
            snprintf(p, sizeof p, "%s/help-%d.png", pv, hp + 1);
            CHECK(jk_png_write(p, &f) == 0);
        }
    }
    jkiv_app_free(&a);
}

/* r17: a PE32 with one section holding an import table that names the given DLLs (NULL-terminated, at most 3) */
static void fake_exe_imp(const char *path, uint32_t soi, unsigned a, unsigned b, unsigned c, unsigned d, const char *const *dlls)
{
    unsigned char x[0x400];
    memset(x, 0, sizeof x);
    x[0] = 'M'; x[1] = 'Z';
    wr32(x + 0x3c, 0x80);
    memcpy(x + 0x80, "PE\0\0", 4);
    x[0x86] = 1;                                   /* NumberOfSections */
    x[0x94] = 0xE0;                                /* SizeOfOptionalHeader */
    x[0x98] = 0x0b; x[0x99] = 0x01;
    wr32(x + 0x98 + 56, soi);
    wr32(x + 0x98 + 92, 16);                       /* NumberOfRvaAndSizes */
    wr32(x + 0x98 + 96 + 8, 0x1000);               /* the import directory */
    unsigned char *sec = x + 0x80 + 24 + 0xE0;
    memcpy(sec, ".idata", 6);
    wr32(sec + 8, 0x200); wr32(sec + 12, 0x1000); wr32(sec + 16, 0x200); wr32(sec + 20, 0x200);
    for (int i = 0; dlls && dlls[i] && i < 3; i++) {
        wr32(x + 0x200 + i * 20 + 12, 0x1100 + (uint32_t)i * 0x20);
        snprintf((char *)x + 0x300 + i * 0x20, 0x20, "%s", dlls[i]);
    }
    static const unsigned char sig[4] = { 0xBD, 0x04, 0xEF, 0xFE };
    memcpy(x + 0x380, sig, 4);
    wr32(x + 0x388, a << 16 | b);
    wr32(x + 0x38c, c << 16 | d);
    put_bin(path, x, sizeof x);
}

static int count_of(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = hay; (p = strstr(p, needle)); p++) n++;
    return n;
}

/* r17 (owner, restated): the Complete Edition is detected (version, file size, no xlive import) and noted, never refused */
static void r17_complete_edition_note(void)
{
    static const char *const XL[] = { "xlive.dll", "d3d9.dll", NULL };
    static const char *const NOXL[] = { "d3d9.dll", "kernel32.dll", NULL };
    char d[300], p[400];
    tmp_dir(d, sizeof d);
    snprintf(p, sizeof p, "%s/GTAIV.exe", d);
    JkivExe e;
    fake_exe_imp(p, JKIV_SOI_IV, 1, 0, 8, 0, XL);
    jkiv_exe_inspect(d, &e);
    CHECK(e.imports_xlive && (e.ual_imports & 1u) && e.recommended && !e.complete_edition);
    CHECK(e.ual_imports & (1u << 5));              /* d3d9.dll is jkiv_ual_names[5] */
    CHECK(!strcmp(jkiv_ual_names[0], "xlive.dll") && !strcmp(jkiv_ual_names[5], "d3d9.dll"));
    for (int i = 0; jkiv_ual_names[i]; i++) CHECK(strcasecmp(jkiv_ual_names[i], "binkw32.dll"));   /* VC ships the real one */
    fake_exe_imp(p, JKIV_SOI_IV, 1, 2, 0, 59, NOXL);
    jkiv_exe_inspect(d, &e);
    CHECK(e.complete_edition && !e.recommended && !e.variant && strstr(e.label, "Complete Edition 1.2.0.59"));
    fake_exe_imp(p, 0x1000000, 1, 1, 0, 0, NOXL);  /* a 1.1+ exe without Games for Windows Live */
    jkiv_exe_inspect(d, &e);
    CHECK(e.complete_edition && !e.imports_xlive);
    fake_exe_imp(p, 0x1000000, 1, 0, 7, 0, NOXL);  /* an old 1.0.x without the import: general patches, not refused */
    jkiv_exe_inspect(d, &e);
    CHECK(!e.complete_edition && !e.recommended);
    tmp_rm_rf(d);
    {   /* the CE file size alone (17,422,976 bytes), even with a 1.0.8.0 version block */
        size_t n = (size_t)JKIV_CE_SIZE;
        unsigned char *big = calloc(1, n);
        CHECK(big != NULL);
        if (big) {
            big[0] = 'M'; big[1] = 'Z'; wr32(big + 0x3c, 0x80); memcpy(big + 0x80, "PE\0\0", 4);
            big[0x98] = 0x0b; big[0x99] = 0x01; wr32(big + 0x98 + 56, JKIV_SOI_IV);
            static const unsigned char sig[4] = { 0xBD, 0x04, 0xEF, 0xFE };
            memcpy(big + 0x200, sig, 4); wr32(big + 0x208, 1u << 16 | 0); wr32(big + 0x20c, 8u << 16 | 0);
            jkiv_exe_parse(big, n, &e);
            CHECK(e.complete_edition && !e.recommended && e.size == JKIV_CE_SIZE);
            jkiv_exe_parse(big, n - 4, &e);
            CHECK(!e.complete_edition && e.recommended);
            free(big);
        }
    }
    /* owner (restated): never blocked. PLAY proceeds (the general patches), the information line names 1.0.8.0 */
    char exe[600];
    snprintf(exe, sizeof exe, "%s/GTAIV/GTAIV.exe", ROOT);
    fake_exe_imp(exe, 0x1000000, 1, 2, 0, 59, NOXL);
    tmp_put(ROOT, "GTAIV/plugins/ZMenuIV.asi", "trainer\n");
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].exe.complete_edition && !a.m.g[0].exe.recommended && !a.m.g[0].loader_put && a.m.g[0].iv_req == 0);
    char why[300] = "";
    a.m.screen = JKS_HOME;
    int pr = jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why);   /* the first PLAY may stop to say what it set aside */
    CHECK(pr == 0 || (a.m.screen == JKS_MESSAGE && !strcmp(a.m.msg_head, JK_S_ASIDE_HEAD)));
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && a.dec.start == 1 && !strcmp(a.dec.profile_id, "jkiv-gtaiv"));
    CHECK(strcmp(a.m.msg_head, "E204") && strcmp(a.m.msg_head, "E211"));
    CHECK(!strcmp(JK_S_NOTE_VERSION, "JKIV is made for GTA IV 1.0.8.0. Other versions (e.g. Complete Edition) are not supported."));
    CHECK(!strcmp(JK_S_CHIP_CE, "not supported") && !strcmp(JK_S_G_IV, "GTA IV 1.0.8.0"));
    {   /* the note is drawn on home and GAME FOLDER (smoke test: the screens draw with a CE exe) */
        static JkFrame f;
        static uint8_t px[JK_W * JK_H * 4];
        f = (JkFrame){ px, JK_W, JK_H, JK_W * 4 };
        a.m.active = 0;
        a.m.screen = JKS_HOME; jkiv_draw(&f, &a.m);
        a.m.screen = JKS_FOLDER; jkiv_draw(&f, &a.m);
    }
    CHECK(jkiv_app_restore_set_aside(&a, JKIV_GTAIV) >= 0);
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/GTAIV/plugins/ZMenuIV.asi", ROOT);
    unlink(p);
    fake_exe(exe, JKIV_SOI_IV, 1, 0, 8, 0);
}

/* r17 (owner requirement 5): xlive.dll (UAL), plugins/XLivelessAddon.asi + .ini are laid on at PLAY like vcfast.asi: a
 * player's different file is backed up and journaled, REMOVE puts it back exactly; JKIV's own copy goes */
static int file_eq(const char *dir, const char *rel, const char *text)
{
    static char b[4096];
    return tmp_get(dir, rel, b, sizeof b) > 0 && !strcmp(b, text);
}

static void xl_clean(void)
{
    static const char *const R[] = { "xlive.dll", "XLive.DLL", "XLivelessAddon.asi", "XLivelessAddon.ini", "plugins/XLivelessAddon.asi",
                                     "plugins/XLivelessAddon.ini", "plugins/XLIVELESSADDON.asi", "plugins/xlivelessaddon.ini", "version.dll", NULL };
    for (const char *const *r = R; *r; r++) { char p[700]; snprintf(p, sizeof p, "%s/GTAIV/%s", ROOT, *r); unlink(p); }
}

static void r17_asi_loader_install(void)
{
    static const char *const XL[] = { "xlive.dll", "d3d9.dll", NULL };
    static const char *const INI = "[MAIN]\nCustomSavePath = \"Profiles\"\n";
    char exe[600], why[300] = "", ual[65];
    static char buf[8192];
    jk_sha256_hex("ual stand-in\n", strlen("ual stand-in\n"), ual);
    snprintf(exe, sizeof exe, "%s/GTAIV/GTAIV.exe", ROOT);
    xl_clean();
    JkivServices s = services();
    static JkivApp a;
    /* no xlive import (the default fake exe): nothing is laid on */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(!a.m.g[0].exe.imports_xlive && !a.m.g[0].loader_put && !a.m.g[0].xla_put && a.m.g[0].loader_missing);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && !tmp_exists(ROOT, "GTAIV/xlive.dll"));
    jkiv_app_free(&a);
    fake_exe_imp(exe, JKIV_SOI_IV, 1, 0, 8, 0, XL);
    /* 1. nothing there: all three laid on, journaled once each (before none); a second PLAY adds nothing; REMOVE takes them out */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].loader_put && a.m.g[0].xla_put && a.m.g[0].iv_req == 0 && !a.m.g[0].loader_missing && !a.m.g[1].loader_put);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(file_eq(ROOT, "GTAIV/xlive.dll", "ual stand-in\n") && file_eq(ROOT, "GTAIV/plugins/XLivelessAddon.asi", "xla stand-in\n")
          && file_eq(ROOT, "GTAIV/plugins/XLivelessAddon.ini", INI));
    CHECK(tmp_get(SYS, "games/gtaiv/install.txt", buf, sizeof buf) > 0);
    char want[200];
    snprintf(want, sizeof want, "journal xlive.dll before none after %s backup - at ", ual);
    CHECK(count_of(buf, want) == 1 && count_of(buf, "journal plugins/XLivelessAddon.asi before none") == 1
          && count_of(buf, "journal plugins/XLivelessAddon.ini before none") == 1);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(tmp_get(SYS, "games/gtaiv/install.txt", buf, sizeof buf) > 0 && count_of(buf, "journal ") - count_of(buf, "journal vcfast") == 3);
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].installed == JKIV_INST_OK && !a.m.g[0].loader_put && !a.m.g[0].xla_put);   /* the journal does not count */
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3);
    CHECK(!tmp_exists(ROOT, "GTAIV/xlive.dll") && !tmp_exists(ROOT, "GTAIV/plugins/XLivelessAddon.asi") && !tmp_exists(ROOT, "GTAIV/plugins/XLivelessAddon.ini"));
    jkiv_app_free(&a);
    /* 2. the player's own different files, other letter case: laid on under their names, backed up; REMOVE puts them back */
    tmp_put(ROOT, "GTAIV/XLive.DLL", "the player's loader\n");
    tmp_put(ROOT, "GTAIV/plugins/XLIVELESSADDON.asi", "the player's addon\n");
    tmp_put(ROOT, "GTAIV/plugins/xlivelessaddon.ini", "[MAIN]\nSkipIntro = 1\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].loader_put && a.m.g[0].xla_put);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(file_eq(ROOT, "GTAIV/XLive.DLL", "ual stand-in\n") && !tmp_exists(ROOT, "GTAIV/xlive.dll"));
    CHECK(file_eq(ROOT, "GTAIV/plugins/XLIVELESSADDON.asi", "xla stand-in\n") && !tmp_exists(ROOT, "GTAIV/plugins/XLivelessAddon.asi"));
    CHECK(file_eq(ROOT, "GTAIV/plugins/xlivelessaddon.ini", "[MAIN]\nSkipIntro = 1\n"));   /* the player's ini (settings) stays */
    CHECK(tmp_get(SYS, "games/gtaiv/install.txt", buf, sizeof buf) > 0 && strstr(buf, "journal XLive.DLL before ") && !strstr(buf, "journal XLive.DLL before none")
          && !strstr(buf, "xlivelessaddon.ini"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 2);
    CHECK(file_eq(ROOT, "GTAIV/XLive.DLL", "the player's loader\n") && file_eq(ROOT, "GTAIV/plugins/XLIVELESSADDON.asi", "the player's addon\n")
          && file_eq(ROOT, "GTAIV/plugins/xlivelessaddon.ini", "[MAIN]\nSkipIntro = 1\n"));
    jkiv_app_free(&a);
    xl_clean();
    /* 3. the same files as JKIV's already there (as in the VCANGE pack): nothing to do, nothing journaled, REMOVE keeps them */
    tmp_put(ROOT, "GTAIV/xlive.dll", "ual stand-in\n");
    tmp_put(ROOT, "GTAIV/plugins/XLivelessAddon.asi", "xla stand-in\n");
    tmp_put(ROOT, "GTAIV/plugins/XLivelessAddon.ini", INI);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && !a.m.g[0].loader_put && !a.m.g[0].xla_put);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(tmp_get(SYS, "games/gtaiv/install.txt", buf, sizeof buf) > 0 && !strstr(buf, "journal xlive") && !strstr(buf, "XLivelessAddon"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 0 && tmp_exists(ROOT, "GTAIV/xlive.dll") && tmp_exists(ROOT, "GTAIV/plugins/XLivelessAddon.asi"));
    jkiv_app_free(&a);
    xl_clean();
    /* 4. the player's addon in the folder itself: that one is laid on (never a second addon in plugins/), the ini beside it */
    tmp_put(ROOT, "GTAIV/XLivelessAddon.asi", "addon in the folder itself\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(file_eq(ROOT, "GTAIV/XLivelessAddon.asi", "xla stand-in\n") && file_eq(ROOT, "GTAIV/XLivelessAddon.ini", INI));
    CHECK(!tmp_exists(ROOT, "GTAIV/plugins/XLivelessAddon.asi"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3 && file_eq(ROOT, "GTAIV/XLivelessAddon.asi", "addon in the folder itself\n")
          && !tmp_exists(ROOT, "GTAIV/XLivelessAddon.ini"));
    jkiv_app_free(&a);
    xl_clean();
    /* 5. review #6: another UAL under a proxy name the exe loads (version.dll): the warning, then PLAY sets it aside
     *    (journaled; REMOVE puts it back); a plain DLL of that name, or a UAL under a name the exe does not load: untouched */
    static const char *const XLV[] = { "xlive.dll", "d3d9.dll", "version.dll", NULL };
    fake_exe_imp(exe, JKIV_SOI_IV, 1, 0, 8, 0, XLV);
    for (int isual = 0; isual < 2; isual++) {
        const char *body = isual ? "MZ..IsUltimateASILoader..\n" : "another dll\n";
        tmp_put(ROOT, "GTAIV/version.dll", body);
        tmp_put(ROOT, "GTAIV/winmm.dll", "MZ..IsUltimateASILoader..\n");   /* not imported by this exe */
        CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].loader_put);
        CHECK(isual ? !strcmp(a.m.g[0].other_loader, "version.dll") : !a.m.g[0].other_loader[0]);
        a.m.screen = JKS_HOME;
        int pr = jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why);
        if (isual) {
            CHECK(pr != 0 && !strcmp(a.m.msg_head, JK_S_ASIDE_HEAD) && strstr(a.m.msg, "version.dll") && !tmp_exists(ROOT, "GTAIV/version.dll"));
            a.m.screen = JKS_HOME;
            CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
        } else {
            CHECK(pr == 0 && file_eq(ROOT, "GTAIV/version.dll", body));
        }
        CHECK(file_eq(ROOT, "GTAIV/winmm.dll", "MZ..IsUltimateASILoader..\n"));
        CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3 && file_eq(ROOT, "GTAIV/version.dll", body));
        jkiv_app_free(&a);
        xl_clean();
        char wp[700];
        snprintf(wp, sizeof wp, "%s/GTAIV/winmm.dll", ROOT);
        unlink(wp);
    }
    fake_exe_imp(exe, JKIV_SOI_IV, 1, 0, 8, 0, XL);
    /* 5b. review #7: the player's classic XLiveless xlive.dll (not a UAL) is replaced by UAL, backed up, REMOVE restores it */
    tmp_put(ROOT, "GTAIV/xlive.dll", "classic xliveless xlive (not a UAL)\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].loader_put && !a.m.g[0].other_loader[0]);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && file_eq(ROOT, "GTAIV/xlive.dll", "ual stand-in\n"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3 && file_eq(ROOT, "GTAIV/xlive.dll", "classic xliveless xlive (not a UAL)\n"));
    jkiv_app_free(&a);
    xl_clean();
    /* 5c. review #16: a plugins/ folder JKIV made goes again at REMOVE when it is empty; review #5: journal before copy */
    {
        char pl[700];
        snprintf(pl, sizeof pl, "%s/GTAIV/plugins", ROOT);
        tmp_rm_rf(pl);
        CHECK(jkiv_app_init(&a, &s, NULL) == 0 && jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
        CHECK(tmp_get(SYS, "games/gtaiv/install.txt", buf, sizeof buf) > 0 && strstr(buf, "journal plugins/ before none after dir backup - at "));
        CHECK(strstr(buf, "journal plugins/ before none") < strstr(buf, "journal plugins/XLivelessAddon.asi before none"));
        CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 5 && !jk_fs_is_dir(pl));
        jkiv_app_free(&a);
        /* a player's file in that folder keeps it */
        CHECK(jkiv_app_init(&a, &s, NULL) == 0 && jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
        tmp_put(ROOT, "GTAIV/plugins/mine.asi", "mine\n");
        CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3 && file_eq(ROOT, "GTAIV/plugins/mine.asi", "mine\n"));
        jkiv_app_free(&a);
        snprintf(pl, sizeof pl, "%s/GTAIV/plugins/mine.asi", ROOT);
        unlink(pl);
    }
    {
        char w[200], d[300], nm[64];
        snprintf(w, sizeof w, JK_S_CHIP_OTHER_UAL, "version.dll");
        CHECK(!strcmp(w, "Second ASI loader set aside at PLAY: version.dll"));
        tmp_dir(d, sizeof d);
        tmp_put(d, "xlive.dll", "MZ IsUltimateASILoader\n");   /* xlive.dll itself is never "another" */
        CHECK(jkiv_other_ual(d, ~0u, nm, sizeof nm) == 0 && !nm[0]);
        tmp_put(d, "Version.DLL", "MZ IsUltimateASILoader\n");
        CHECK(jkiv_other_ual(d, 0u, nm, sizeof nm) == 0);                     /* not loaded by the exe: not counted */
        CHECK(jkiv_other_ual(d, ~0u, nm, sizeof nm) == 1 && !strcmp(nm, "Version.DLL"));
        tmp_rm_rf(d);
    }
    /* 6. RE-APPLY lays a missing or changed one on again */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    char p[700];
    snprintf(p, sizeof p, "%s/GTAIV/xlive.dll", ROOT);
    unlink(p);
    CHECK(jkiv_app_repair(&a, JKIV_GTAIV) >= 1 && file_eq(ROOT, "GTAIV/xlive.dll", "ual stand-in\n"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3 && !tmp_exists(ROOT, "GTAIV/xlive.dll"));
    jkiv_app_free(&a);
    /* 7. the switch off and no addon: the only refusal left (E211), nothing written */
    {
        static char before[8192], after[8192];
        before[0] = after[0] = 0;
        (void)tmp_get(SYS, "games/gtaiv/install.txt", before, sizeof before);
        CHECK(jkiv_app_init(&a, &s, NULL) == 0);
        a.eng.cap_asi_loader = 0;
        a.m.g[0].iv_req = jkiv_iv_requirements(a.m.g[0].dir, &a.m.g[0].exe);
        CHECK(a.m.g[0].iv_req == JKIV_IVREQ_XLIVELESS);
        CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) < 0 && !strcmp(a.m.msg_head, "E211"));
        CHECK(!strcmp(a.m.msg, "GTA IV 1.0.8.0 needs XLivelessAddon.asi in plugins\\ and an ASI loader (xlive.dll)."));
        (void)tmp_get(SYS, "games/gtaiv/install.txt", after, sizeof after);
        CHECK(!strcmp(before, after) && !tmp_exists(ROOT, "GTAIV/xlive.dll"));
        jkiv_app_free(&a);
    }
    CHECK(!strcmp(JK_S_IV_REQ_XLA, "Needs XLivelessAddon.asi in plugins\\"));
    /* 8. a general (non-1.0.8.0) exe that imports xlive.dll gets nothing */
    fake_exe_imp(exe, 0x1000000, 1, 0, 7, 0, XL);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && !a.m.g[0].loader_put && !a.m.g[0].xla_put && a.m.g[0].iv_req == 0);
    jkiv_app_free(&a);
    fake_exe(exe, JKIV_SOI_IV, 1, 0, 8, 0);
}

/* r17 (owner requirement 5): a clean folder gets JKIV's FusionFix at PLAY with no menu step; a different player file is
 * backed up and REMOVE puts it back; the player's FusionFix cfg is never replaced (only the two line edits); USE MINE holds */
static void r17_ff_lay_on(void)
{
    char list[2048] = "", dir[400], why[300] = "", p[700];
    static char buf[8192];
    static const char OURCFG[] = "[MAIN]\nGraphicsAPI = 0\n[FRAMELIMIT]\nFpsLimitPreset = 2\n";
    ff_put("plugins/GTAIV.EFLC.FusionFix.asi", "ff ours asi\n", list, sizeof list);
    ff_put("plugins/GTAIV.EFLC.FusionFix.cfg", OURCFG, list, sizeof list);
    ff_put("update/x.dat", "ff data\n", list, sizeof list);
    snprintf(dir, sizeof dir, "%s/fusionfix/gtaiv", FILES);
    tmp_put(dir, "files.txt", list);
    snprintf(p, sizeof p, "%s/GTAIV/plugins", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/GTAIV/update", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/games/gtaiv/ff-choice.txt", SYS); unlink(p);
    snprintf(p, sizeof p, "%s/games/gtaiv/fusionfix.txt", SYS); unlink(p);
    JkivServices s = services();
    s.wall_time = s_wall;
    static JkivApp a;
    /* 1. clean folder: PLAY lays every file on (the cfg too, as there is none), journaled; the state reads JKIV's */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].ff == JKIV_FF_NONE);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(file_eq(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.asi", "ff ours asi\n") && file_eq(ROOT, "GTAIV/update/x.dat", "ff data\n")
          && file_eq(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.cfg", OURCFG));
    CHECK(a.m.g[0].ff == JKIV_FF_JKIV);
    CHECK(tmp_get(SYS, "games/gtaiv/fusionfix.txt", buf, sizeof buf) > 0 && strstr(buf, "put plugins/GTAIV.EFLC.FusionFix.asi\n")
          && strstr(buf, "put update/x.dat\n") && strstr(buf, "put plugins/GTAIV.EFLC.FusionFix.cfg\n"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) > 0);
    CHECK(!tmp_exists(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.asi") && !tmp_exists(ROOT, "GTAIV/update/x.dat"));
    { char ud[700]; snprintf(ud, sizeof ud, "%s/GTAIV/update", ROOT); CHECK(!jk_fs_is_dir(ud)); }   /* the folder JKIV made goes */
    jkiv_app_free(&a);
    /* 2. the player's own FusionFix (other letter case) and cfg with their settings: the asi laid on under its name and
     *    backed up, the cfg kept (only the two keys), REMOVE puts the player's asi back exactly */
    snprintf(p, sizeof p, "%s/GTAIV/plugins", ROOT); tmp_rm_rf(p);
    tmp_put(ROOT, "GTAIV/plugins/gtaiv.eflc.fusionfix.asi", "player ff asi\n");
    tmp_put(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.cfg", "[MAIN]\nGraphicsAPI = 1\nWindowed = 1\n[FRAMELIMIT]\nFpsLimitPreset = 7\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].ff == JKIV_FF_YOURS);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(file_eq(ROOT, "GTAIV/plugins/gtaiv.eflc.fusionfix.asi", "ff ours asi\n") && !tmp_exists(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.asi"));
    CHECK(file_eq(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.cfg", "[MAIN]\nGraphicsAPI = 0\nWindowed = 1\n[FRAMELIMIT]\nFpsLimitPreset = 2\n"));
    CHECK(tmp_get(SYS, "games/gtaiv/fusionfix.txt", buf, sizeof buf) > 0 && !strstr(buf, "put plugins/GTAIV.EFLC.FusionFix.cfg"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) > 0);
    CHECK(file_eq(ROOT, "GTAIV/plugins/gtaiv.eflc.fusionfix.asi", "player ff asi\n") && !tmp_exists(ROOT, "GTAIV/update/x.dat"));
    CHECK(file_eq(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.cfg", "[MAIN]\nGraphicsAPI = 1\nWindowed = 1\n[FRAMELIMIT]\nFpsLimitPreset = 7\n"));
    jkiv_app_free(&a);
    /* 3. USE MINE holds: PLAY lays nothing on; USE JKIV'S returns to the default */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    a.m.active = 0; a.m.screen = JKS_FF; a.m.ff_focus = 1;
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(tmp_exists(SYS, "games/gtaiv/ff-choice.txt"));
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && file_eq(ROOT, "GTAIV/plugins/gtaiv.eflc.fusionfix.asi", "player ff asi\n"));
    CHECK(jkiv_app_repair(&a, JKIV_GTAIV) >= 0 && file_eq(ROOT, "GTAIV/plugins/gtaiv.eflc.fusionfix.asi", "player ff asi\n"));
    a.m.screen = JKS_FF; a.m.ff_focus = 0;
    jkiv_app_press(&a, JK_PAD_CROSS);
    CHECK(!tmp_exists(SYS, "games/gtaiv/ff-choice.txt") && file_eq(ROOT, "GTAIV/plugins/gtaiv.eflc.fusionfix.asi", "ff ours asi\n"));
    /* 4. RE-APPLY lays a missing file on again */
    snprintf(p, sizeof p, "%s/GTAIV/update/x.dat", ROOT); unlink(p);
    CHECK(jkiv_app_repair(&a, JKIV_GTAIV) >= 1 && file_eq(ROOT, "GTAIV/update/x.dat", "ff data\n"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) > 0 && file_eq(ROOT, "GTAIV/plugins/gtaiv.eflc.fusionfix.asi", "player ff asi\n"));
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/fusionfix", FILES); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/GTAIV/plugins", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/GTAIV/update", ROOT); tmp_rm_rf(p);
    snprintf(p, sizeof p, "%s/games/gtaiv/ff-choice.txt", SYS); unlink(p);
    snprintf(p, sizeof p, "%s/games/gtaiv/fusionfix.txt", SYS); unlink(p);
}

/* review #8: the first time JKIV lays XLivelessAddon into a folder that had none, the prefix's saves are COPIED into the
 * CustomSavePath folder when that one holds none (originals stay, journaled); not again, not over existing saves */
static void r17_saves_follow_addon(void)
{
    static const char *const XL[] = { "xlive.dll", "d3d9.dll", NULL };
    const char *SD = "prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_0123456789abcdef";
    char exe[600], p[700], why[300] = "", cmd[1200];
    static char buf[4096];
    snprintf(exe, sizeof exe, "%s/GTAIV/GTAIV.exe", ROOT);
    xl_clean();
    snprintf(cmd, sizeof cmd, "rm -rf '%s/GTAIV/Profiles' '%s/prefixes/gtaiv/drive_c/users/jkivhost/AppData'", ROOT, SYS);
    CHECK(system(cmd) == 0);
    snprintf(p, sizeof p, "%s/SGTA40001", SD); tmp_put(SYS, p, "prefix save one\n");
    snprintf(p, sizeof p, "%s/SGTA40002", SD); tmp_put(SYS, p, "prefix save two\n");
    snprintf(p, sizeof p, "%s/games/gtaiv/saves-copied.txt", SYS); unlink(p);
    fake_exe_imp(exe, JKIV_SOI_IV, 1, 0, 8, 0, XL);
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].xla_put);
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(file_eq(ROOT, "GTAIV/Profiles/SGTA40001", "prefix save one\n") && file_eq(ROOT, "GTAIV/Profiles/SGTA40002", "prefix save two\n"));
    snprintf(p, sizeof p, "%s/SGTA40001", SD);
    CHECK(file_eq(SYS, p, "prefix save one\n"));                                  /* the original stays */
    CHECK(tmp_get(SYS, "games/gtaiv/saves-copied.txt", buf, sizeof buf) > 0 && count_of(buf, "copy Profiles/SGTA4000") == 2);
    /* the game saves on: a second PLAY copies nothing again (the addon was already there) */
    tmp_put(ROOT, "GTAIV/Profiles/SGTA40001", "played on\n");
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0 && file_eq(ROOT, "GTAIV/Profiles/SGTA40001", "played on\n"));
    CHECK(tmp_get(SYS, "games/gtaiv/saves-copied.txt", buf, sizeof buf) > 0 && count_of(buf, "copy ") == 2);
    /* REMOVE: the copied saves stay */
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3 && tmp_exists(ROOT, "GTAIV/Profiles/SGTA40002"));
    jkiv_app_free(&a);
    /* the addon goes in again but Profiles/ already holds saves: nothing copied */
    snprintf(p, sizeof p, "%s/GTAIV/Profiles/SGTA40002", ROOT); unlink(p);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) == 0);
    CHECK(!tmp_exists(ROOT, "GTAIV/Profiles/SGTA40002") && tmp_get(SYS, "games/gtaiv/saves-copied.txt", buf, sizeof buf) > 0 && count_of(buf, "copy ") == 2);
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3);
    jkiv_app_free(&a);
    snprintf(cmd, sizeof cmd, "rm -rf '%s/GTAIV/Profiles' '%s/prefixes/gtaiv/drive_c/users/jkivhost/AppData'", ROOT, SYS);
    CHECK(system(cmd) == 0);
    xl_clean();
    fake_exe(exe, JKIV_SOI_IV, 1, 0, 8, 0);
}

/* coordinator r17: VC Nextgen gets the same xlive.dll / XLivelessAddon overlay as GTA IV (laid on with backup, REMOVE
 * restores); without the exe's xlive import (or with the switch off) the VC requirement still applies */
static void r17_vc_loader_install(void)
{
    static const char *const XL[] = { "xlive.dll", "binkw32.dll", NULL };
    char exe[600], p[600], buf[512], why[300] = "";
    snprintf(exe, sizeof exe, "%s/VC/GTAIV.exe", ROOT);
    fake_exe_imp(exe, JKIV_SOI_VC, 1, 0, 8, 0, XL);
    snprintf(p, sizeof p, "%s/VC/xlive.dll", ROOT);
    unlink(p);
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[1].exe.imports_xlive && !strcmp(a.m.g[1].exe.variant, "vc"));
    CHECK(a.m.g[1].req_missing == 0 && a.m.g[1].loader_put && a.m.g[1].xla_put);   /* no E210 for the loader */
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    CHECK(tmp_get(ROOT, "VC/xlive.dll", buf, sizeof buf) > 0 && !strcmp(buf, "ual stand-in\n"));
    CHECK(tmp_get(ROOT, "VC/plugins/XLivelessAddon.asi", buf, sizeof buf) > 0 && !strcmp(buf, "xla stand-in\n"));
    CHECK(tmp_exists(ROOT, "VC/plugins/XLivelessAddon.ini"));
    static char rec[8192];
    CHECK(tmp_get(SYS, "games/vc/install.txt", rec, sizeof rec) > 0 && count_of(rec, "journal xlive.dll before none") == 1
          && count_of(rec, "journal plugins/XLivelessAddon.asi before none") == 1);
    CHECK(!tmp_exists(ROOT, "GTAIV/xlive.dll"));                       /* the other game untouched */
    CHECK(jkiv_app_remove_changes(&a, JKIV_VC) >= 3 && !tmp_exists(ROOT, "VC/xlive.dll") && !tmp_exists(ROOT, "VC/plugins/XLivelessAddon.asi"));
    jkiv_app_free(&a);
    /* the pack's own different xlive.dll and addon: backed up, JKIV's laid on, REMOVE puts the pack's back */
    tmp_put(ROOT, "VC/XLIVE.dll", "the pack's loader\n");
    tmp_put(ROOT, "VC/plugins/XLivelessAddon.asi", "the pack's addon\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[1].loader_put && a.m.g[1].xla_put && a.m.g[1].req_missing == 0);
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) == 0);
    CHECK(tmp_get(ROOT, "VC/XLIVE.dll", buf, sizeof buf) > 0 && !strcmp(buf, "ual stand-in\n") && !tmp_exists(ROOT, "VC/xlive.dll"));
    CHECK(tmp_get(ROOT, "VC/plugins/XLivelessAddon.asi", buf, sizeof buf) > 0 && !strcmp(buf, "xla stand-in\n"));
    CHECK(tmp_get(SYS, "games/vc/install.txt", rec, sizeof rec) > 0 && strstr(rec, "journal XLIVE.dll before ") && !strstr(rec, "journal XLIVE.dll before none"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_VC) >= 3);
    CHECK(tmp_get(ROOT, "VC/XLIVE.dll", buf, sizeof buf) > 0 && !strcmp(buf, "the pack's loader\n"));
    CHECK(tmp_get(ROOT, "VC/plugins/XLivelessAddon.asi", buf, sizeof buf) > 0 && !strcmp(buf, "the pack's addon\n"));
    CHECK(!tmp_exists(ROOT, "VC/plugins/XLivelessAddon.ini"));
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/VC/XLIVE.dll", ROOT);
    unlink(p);
    /* the switch off and no xlive.dll: the VC requirement refuses as before (E210), nothing put */
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    a.eng.cap_asi_loader = 0;
    a.m.g[1].loader_put = 0;
    a.m.g[1].req_missing = jkiv_vc_requirements(a.m.g[1].dir, &a.m.g[1].exe);
    CHECK(a.m.g[1].req_missing == JKIV_REQ_LOADER);
    CHECK(jkiv_app_prepare_play(&a, JKIV_VC, why, sizeof why) < 0 && !strcmp(a.m.msg_head, "E210") && !tmp_exists(ROOT, "VC/xlive.dll"));
    jkiv_app_free(&a);
    snprintf(p, sizeof p, "%s/VC/plugins/XLivelessAddon.asi", ROOT);
    unlink(p);
    fake_exe(exe, JKIV_SOI_VC, 1, 0, 8, 0);
    tmp_put(ROOT, "VC/xlive.dll", "ual\n");
}

/* coordinator r17: with XLivelessAddon (CustomSavePath = "Profiles") imported saves go to GTAIV/Profiles/ (flat, as the
 * game keeps them there), also while Profiles/ is still empty; without the addon: the old place */
static void r17_save_import_profiles(void)
{
    JkivServices s = services();
    static JkivApp a;
    char p[700], buf[256], cmd[1200];
    const char *SD = "prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_0123456789abcdef";
    snprintf(cmd, sizeof cmd, "rm -rf '%s/GTAIV/Profiles'", ROOT);
    CHECK(system(cmd) == 0);
    snprintf(p, sizeof p, "%s/SGTA40001", SD);
    tmp_put(SYS, p, "prefix save\n");
    /* 1. no addon: the prefix's save folder, as before (a Profiles folder without the addon means nothing) */
    tmp_put(ROOT, "GTAIV/Profiles/keep.txt", "x\n");
    tmp_put(ROOT, "Import/GTAIV/SGTA40010", "mine ten\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(jkiv_app_import_saves(&a, JKIV_GTAIV) == 1);
    snprintf(p, sizeof p, "%s/SGTA40010", SD);
    CHECK(tmp_get(SYS, p, buf, sizeof buf) > 0 && !strcmp(buf, "mine ten\n") && !tmp_exists(ROOT, "GTAIV/Profiles/SGTA40010"));
    jkiv_app_free(&a);
    snprintf(cmd, sizeof cmd, "rm -rf '%s/GTAIV/Profiles'", ROOT);
    CHECK(system(cmd) == 0);
    /* 2. the addon (the player's) with CustomSavePath = "Profiles" and no Profiles folder yet: made, the save goes in
     *    flat, the newer prefix save does not pull it away */
    tmp_put(ROOT, "GTAIV/plugins/XLivelessAddon.asi", "the player's addon\n");
    tmp_put(ROOT, "GTAIV/plugins/XLivelessAddon.ini", "[MAIN]\r\nCustomSavePath = \"Profiles\"\r\n");
    tmp_put(ROOT, "Import/GTAIV/SGTA40011", "mine eleven\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(jkiv_app_import_saves(&a, JKIV_GTAIV) == 1);
    CHECK(tmp_get(ROOT, "GTAIV/Profiles/SGTA40011", buf, sizeof buf) > 0 && !strcmp(buf, "mine eleven\n"));
    snprintf(p, sizeof p, "%s/SGTA40011", SD);
    CHECK(!tmp_exists(SYS, p) && strstr(a.m.msg, "GTAIV/Profiles"));
    /* 3. Profiles already holds saves (also in a subfolder): next to the newest one */
    tmp_put(ROOT, "GTAIV/Profiles/ABCD/SGTA40001", "game save in a subfolder\n");
    tmp_put(ROOT, "Import/GTAIV/SGTA40012", "mine twelve\n");
    CHECK(jkiv_app_import_saves(&a, JKIV_GTAIV) == 1);
    CHECK(tmp_get(ROOT, "GTAIV/Profiles/ABCD/SGTA40012", buf, sizeof buf) > 0 && !strcmp(buf, "mine twelve\n"));
    jkiv_app_free(&a);
    snprintf(cmd, sizeof cmd, "rm -rf '%s/GTAIV/Profiles' '%s/GTAIV/plugins/XLivelessAddon.asi' '%s/GTAIV/plugins/XLivelessAddon.ini'", ROOT, ROOT, ROOT);
    CHECK(system(cmd) == 0);
    /* 4. JKIV's own addon, put at this very PLAY: the import of the same PLAY already goes to Profiles/ */
    static const char *const XL[] = { "xlive.dll", "d3d9.dll", NULL };
    char exe[600], why[300] = "";
    snprintf(exe, sizeof exe, "%s/GTAIV/GTAIV.exe", ROOT);
    fake_exe_imp(exe, JKIV_SOI_IV, 1, 0, 8, 0, XL);
    tmp_put(ROOT, "Import/GTAIV/SGTA40013", "mine thirteen\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.g[0].xla_put);
    a.m.screen = JKS_HOME;
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) != 0 && strstr(a.m.msg, "Imported 1 save"));
    CHECK(tmp_get(ROOT, "GTAIV/Profiles/SGTA40013", buf, sizeof buf) > 0 && !strcmp(buf, "mine thirteen\n"));
    CHECK(jkiv_app_remove_changes(&a, JKIV_GTAIV) >= 3 && tmp_exists(ROOT, "GTAIV/Profiles/SGTA40013"));   /* saves stay */
    jkiv_app_free(&a);
    snprintf(cmd, sizeof cmd, "rm -rf '%s/GTAIV/Profiles'", ROOT);
    CHECK(system(cmd) == 0);
    fake_exe(exe, JKIV_SOI_IV, 1, 0, 8, 0);
}

/* r17: the cheat menu row (default OFF): ON adds VCFAST_CHEATS=1 to both games' env, OFF adds nothing; persisted */
static void r17_cheat_toggle(void)
{
    char p[600], why[300] = "", buf[256];
    JkivServices s = services();
    static JkivApp a;
    tmp_put(SYS, "settings.ini", "logs=0\n");
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.cap_cheats && a.m.cheats_on == 0);
    for (int g = 0; g < 2; g++) {
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0);
        snprintf(p, sizeof p, "%s/prefixes/%s/user.reg", SYS, g ? "vc" : "gtaiv");
        CHECK(!file_has(p, "VCFAST_CHEATS"));
    }
    /* SETTINGS > CHEAT MENU (L3+R3) > right = ON */
    a.m.screen = JKS_SETTINGS; a.m.set_focus = JKIV_SET_CHEATS;
    jkiv_app_press(&a, JK_PAD_RIGHT);
    CHECK(a.m.cheats_on == 1);
    CHECK(tmp_get(SYS, "settings.ini", buf, sizeof buf) > 0 && strstr(buf, "cheats=1") && strstr(buf, "logs=0"));
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.cheats_on == 1);   /* kept */
    for (int g = 0; g < 2; g++) {
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0);
        snprintf(p, sizeof p, "%s/prefixes/%s/user.reg", SYS, g ? "vc" : "gtaiv");
        CHECK(file_has(p, "\"VCFAST_CHEATS\"=\"1\""));
    }
    /* logs on keeps the cheat choice */
    a.m.screen = JKS_LOGS; a.m.log_focus = JKIV_LOG_ENABLE;
    jkiv_app_press(&a, JK_PAD_RIGHT);
    CHECK(tmp_get(SYS, "settings.ini", buf, sizeof buf) > 0 && strstr(buf, "cheats=1") && strstr(buf, "logs=1"));
    a.m.screen = JKS_SETTINGS; a.m.set_focus = JKIV_SET_CHEATS;
    jkiv_app_press(&a, JK_PAD_LEFT);
    a.m.screen = JKS_LOGS; a.m.log_focus = JKIV_LOG_ENABLE;
    jkiv_app_press(&a, JK_PAD_LEFT);
    CHECK(a.m.cheats_on == 0 && a.m.logs_on == 0);
    for (int g = 0; g < 2; g++) {   /* OFF again: the old line goes (every VCFAST_ name is ours) */
        CHECK(jkiv_app_prepare_play(&a, g, why, sizeof why) == 0);
        snprintf(p, sizeof p, "%s/prefixes/%s/user.reg", SYS, g ? "vc" : "gtaiv");
        CHECK(!file_has(p, "VCFAST_CHEATS") && file_has(p, "\"VCFAST_DEDUP\"=\"4\""));
    }
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0 && a.m.cheats_on == 0);
    /* without the cap the row is hidden and ON does nothing */
    a.m.cap_cheats = 0;
    a.m.screen = JKS_HOME; a.m.focus = JKIV_HOME_SETTINGS;
    jkiv_app_press(&a, JK_PAD_CROSS);
    for (int i = 0; i < 20; i++) { jkiv_app_press(&a, JK_PAD_DOWN); CHECK(a.m.set_focus != JKIV_SET_CHEATS); }
    jkiv_app_free(&a);
    CHECK(!strcmp(JK_S_SET_CHEATS, "CHEAT MENU (L3+R3)"));
}

/* r17: the tier lines, the 60 entry (the only mode), the limits */
static void r17_engine_lines(void)
{
    JkivEngine e;
    char set[400], why[300] = "";
    static JkivCompose c;
    snprintf(set, sizeof set, "%s/engines/std-38", FILES);
    CHECK(jkiv_engine_load(set, &e, why, sizeof why) == 0);
    for (int g = 0; g < 2; g++)
        for (int ch = 0; ch < 2; ch++)
            for (int l = 0; l < 4; l++) {
                JkivComposeIn in = { g ? "vc" : "gtaiv", 1, 1, l >> 1, l & 1, "/data/JKIV/System", "/data/JKIV/Logs", ch };
                CHECK(jkiv_compose(&e, &in, &c, why, sizeof why) == 0);
                const char *ph = NULL, *ov = NULL, *la = NULL, *mp = NULL, *cheat = NULL;
                int grid = 0, cap = 0;
                for (int i = 0; i < c.nenv; i++) {
                    const char *n = c.env[i].name, *v = c.env[i].val;
                    if (!strcmp(n, "VCFAST_PHYSHELP")) ph = v;
                    if (!strcmp(n, "VCFAST_OVERLAPREAD")) ov = v;
                    if (!strcmp(n, "VCFAST_LOADALL")) la = v;
                    if (!strcmp(n, "VCFAST_MOVIEPIPE")) mp = v;
                    if (!strcmp(n, "VCFAST_CHEATS")) cheat = v;
                    grid |= !strcmp(n, "VCFAST_FRAMEGRID");
                    cap |= !strcmp(n, "VCFAST_BINKCAP");
                    CHECK(!strncmp(n, "DXVK_", 5) || !strncmp(n, "VCFAST_", 7) || !strncmp(n, "JKIV_", 5));   /* the reg filter */
                }
                if (!g) CHECK(ph && !strcmp(ph, "1") && ov && !strcmp(ov, "1") && la && !strcmp(la, "2") && !mp);
                else CHECK(!ph && !ov && !la && mp && !strcmp(mp, "1"));
                CHECK(!grid && !cap);                               /* fps60: no frame grid, no Bink cap */
                CHECK(ch ? cheat && !strcmp(cheat, "1") : !cheat);
                CHECK(c.npenv <= 5 && strlen(c.server_env) <= 259);
                CHECK(!strcmp(c.conf, "conf60") && strstr(c.server_env, "DXVK_PS4_PACE=60v/4000/12/2/4/5000"));
            }
    /* the general tier: no tier lines, the cheat line only when ON */
    JkivComposeIn gen = { "gtaiv", 0, 1, 0, 0, "/data/JKIV/System", "/data/JKIV/Logs", 0 };
    CHECK(jkiv_compose(&e, &gen, &c, why, sizeof why) == 0 && strstr(c.server_env, "DXVK_PS4_PACE=60v/4000/12/2/4/5000"));
    for (int i = 0; i < c.nenv; i++) CHECK(strncmp(c.env[i].name, "VCFAST_", 7));
    /* the shipped engine.ini: [fps60] keeps unset FRAMEGRID, the 30 entry is unchanged, no BINKCAP anywhere */
    char p[600];
    snprintf(p, sizeof p, "%s/engine.ini", set);
    CHECK(file_has(p, "[fps60]\nconf = conf60\nsenv = DXVK_PS4_PACE=60v/4000/12/2/4/5000\nunset = VCFAST_FRAMEGRID\n"));
    CHECK(file_has(p, "[fps30]\nconf = conf30\n") && !file_has(p, "BINKCAP") && !file_has(p, "FRAMEGRID=movie"));
    CHECK(file_has(p, "xliveless = XLivelessAddon.asi ") && file_has(p, "xliveless_ini = XLivelessAddon.ini "));
    {   /* review #14: the shipped engine.ini has no comment line and no bench / dev word (they stay in engine.ini.in) */
        FILE *fp = fopen(p, "r");
        char ln[600];
        int lines = 0, bad = 0;
        while (fp && fgets(ln, sizeof ln, fp)) {
            lines++;
            if (ln[0] == ';' || ln[0] == '#' || strstr(ln, " ;")) bad++;
            char low[600];
            size_t k = 0;
            for (; ln[k] && k + 1 < sizeof low; k++) low[k] = (char)tolower((unsigned char)ln[k]);
            low[k] = 0;
            static const char *const W[] = { "bench", ".238", "owner_", "arm ", "arms", "smooth-", "evidence", "/mnt/", NULL };
            for (const char *const *w = W; *w; w++) if (strstr(low, *w)) bad++;
        }
        if (fp) fclose(fp);
        CHECK(lines > 50 && bad == 0);
        char inp[600];
        snprintf(inp, sizeof inp, "%s/../engines/std-38/engine.ini.in", JK_ROOT_DIR);
        CHECK(file_has(inp, "; Source of every value: bench/arms"));   /* the notes are in the repo only */
    }
    CHECK(file_has(p, "asi_loader = xlive.dll ") && file_has(p, "[cheats.on]\nenv = VCFAST_CHEATS=1\n"));
    jkiv_engine_free(&e);
}

/* r17: plugins known to crash on PS4 (tester 2026-12-18): a warning listing them; nothing is moved or deleted */
static void r17_plugin_warning(void)
{
    char buf[512];
    tmp_put(ROOT, "GTAIV/ScriptHookDotNet.asi", "x");
    tmp_put(ROOT, "GTAIV/Scripts/Trainer.net.dll", "x");
    tmp_put(ROOT, "GTAIV/Scripts/keep.lua", "x");
    tmp_put(ROOT, "GTAIV/plugins/DISCORD_RPC.asi", "x");
    tmp_put(ROOT, "GTAIV/plugins/ScriptHookHook.dll", "x");
    tmp_put(ROOT, "GTAIV/plugins/GTAIV.EFLC.FusionFix.asi", "ff");
    char dir[600];
    snprintf(dir, sizeof dir, "%s/GTAIV", ROOT);
    CHECK(jkiv_plugin_check(dir, buf, sizeof buf, NULL) == 4);
    CHECK(strstr(buf, "ScriptHookDotNet.asi") && strstr(buf, "Scripts/Trainer.net.dll") && strstr(buf, "plugins/DISCORD_RPC.asi"));
    CHECK(strstr(buf, "plugins/ScriptHookHook.dll") && !strstr(buf, "FusionFix") && !strstr(buf, "keep.lua"));
    JkivServices s = services();
    static JkivApp a;
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(a.m.g[0].plugins_warn[0] && strstr(a.m.g[0].plugins_warn, "Trainer.net.dll") && !a.m.g[1].plugins_warn[0]);
    /* coordinator r17: the ones r14 sets aside at PLAY are named as such, "remove" only for the others */
    CHECK(strstr(a.m.g[0].plugins_warn, "ScriptHookDotNet.asi") && !strstr(a.m.g[0].plugins_warn, "DISCORD_RPC")
          && !strstr(a.m.g[0].plugins_warn, "ScriptHookHook"));
    CHECK(strstr(a.m.g[0].aside_warn, "DISCORD_RPC.asi") && strstr(a.m.g[0].aside_warn, "ScriptHookHook.dll")
          && !strstr(a.m.g[0].aside_warn, "Trainer") && !a.m.g[1].aside_warn[0]);
    {
        char t2[400];
        snprintf(t2, sizeof t2, JK_S_CHIP_ASIDE, a.m.g[0].aside_warn);
        CHECK(strstr(t2, "Set aside at PLAY (not used on PS4): ") == t2);
    }
    CHECK(jkiv_plugin_check(dir, buf, sizeof buf, NULL) == 4);
    char w[400];
    snprintf(w, sizeof w, JK_S_CHIP_PLUGINS, a.m.g[0].plugins_warn);
    CHECK(strstr(w, "May crash on PS4: remove ") == w);
    /* the scan moves nothing: every file is still there after the home screen and a rescan */
    jkiv_app_press(&a, JK_PAD_SQUARE);
    CHECK(tmp_exists(ROOT, "GTAIV/ScriptHookDotNet.asi") && tmp_exists(ROOT, "GTAIV/Scripts/Trainer.net.dll"));
    CHECK(tmp_exists(ROOT, "GTAIV/plugins/DISCORD_RPC.asi") && tmp_exists(ROOT, "GTAIV/plugins/ScriptHookHook.dll"));
    /* PLAY: r14 sets those two aside (as the warning said); the others stay and keep their "remove" line */
    char why[300] = "";
    CHECK(jkiv_app_prepare_play(&a, JKIV_GTAIV, why, sizeof why) < 0 && !strcmp(a.m.msg_head, JK_S_ASIDE_HEAD));
    CHECK(!tmp_exists(ROOT, "GTAIV/plugins/DISCORD_RPC.asi") && !tmp_exists(ROOT, "GTAIV/plugins/ScriptHookHook.dll"));
    jkiv_app_free(&a);
    CHECK(jkiv_app_init(&a, &s, NULL) == 0);
    CHECK(!a.m.g[0].aside_warn[0] && strstr(a.m.g[0].plugins_warn, "Trainer.net.dll") && strstr(a.m.g[0].plugins_warn, "ScriptHookDotNet.asi"));
    CHECK(tmp_exists(ROOT, "GTAIV/ScriptHookDotNet.asi") && tmp_exists(ROOT, "GTAIV/Scripts/Trainer.net.dll"));
    CHECK(jkiv_app_restore_set_aside(&a, JKIV_GTAIV) == 2);
    jkiv_app_free(&a);
    static const char *const RM[] = { "ScriptHookDotNet.asi", "Scripts/Trainer.net.dll", "Scripts/keep.lua", "plugins/DISCORD_RPC.asi",
                                      "plugins/ScriptHookHook.dll", "plugins/GTAIV.EFLC.FusionFix.asi", NULL };
    for (const char *const *r = RM; *r; r++) { char p[700]; snprintf(p, sizeof p, "%s/GTAIV/%s", ROOT, *r); unlink(p); }
    CHECK(jkiv_plugin_check(dir, buf, sizeof buf, NULL) == 0 && !buf[0]);
    /* r17 prod rule: no other-project word in any player text added this round */
    const char *const TXT[] = { JK_S_NOTE_VERSION, JK_S_CHIP_CE, JK_S_CHIP_PLUGINS, JK_S_SET_CHEATS, JK_S_HINT_CHEATS, JK_S_FPS_AUTO,
                                JK_S_FPS_AUTO_LONG, JK_S_REC_LINE, JK_S_G_IV, NULL };
    static const char *const BAD[] = { "blur", "jkflow", "jk4speed", "nfs", "prospero", NULL };
    for (const char *const *t = TXT; *t; t++) {
        char low[400];
        size_t k = 0;
        for (; (*t)[k] && k + 1 < sizeof low; k++) low[k] = (char)tolower((unsigned char)(*t)[k]);
        low[k] = 0;
        for (const char *const *b = BAD; *b; b++) CHECK(!strstr(low, *b));
    }
}

/* r15: the app makes JKIV folders as its own uid; FTP (another uid) must still write there */
static void player_dirs_open_for_ftp(void)
{
    char root[256], p[512], sys[512], logs[512];
    tmp_dir(root, sizeof root);
    umask(022);
    snprintf(sys, sizeof sys, "%s/System", root);
    snprintf(logs, sizeof logs, "%s/Logs", root);
    snprintf(p, sizeof p, "%s/GTAIV", root); CHECK(mkdir(p, 0755) == 0);
    snprintf(p, sizeof p, "%s/vc", root);    CHECK(mkdir(p, 0755) == 0);   /* other spelling */
    snprintf(p, sizeof p, "%s/vc/plugins", root); CHECK(mkdir(p, 0755) == 0);
    snprintf(p, sizeof p, "%s/vc/plugins/keep.asi", root); tmp_put(root, "vc/plugins/keep.asi", "x");
    CHECK(chmod(p, 0644) == 0);
    CHECK_EQ(jkiv_layout_make(root, sys, logs), 0);
    const char *open_[] = { "", "/GTAIV", "/vc", "/vc/plugins", "/Import", "/Import/GTAIV", "/Import/VC", "/Logs", NULL };
    for (const char **r = open_; *r; r++) {
        struct stat st;
        snprintf(p, sizeof p, "%s%s", root, *r);
        CHECK(stat(p, &st) == 0 && (st.st_mode & 07777) == 0777);
    }
    struct stat st;
    snprintf(p, sizeof p, "%s/vc/plugins/keep.asi", root);
    CHECK(stat(p, &st) == 0 && (st.st_mode & 07777) == 0644);   /* files untouched */
    CHECK(stat(sys, &st) == 0 && (st.st_mode & 07777) == 0755);  /* System stays the app's own */
    /* a link is never followed */
    char out[256]; tmp_dir(out, sizeof out); CHECK(chmod(out, 0700) == 0);
    snprintf(p, sizeof p, "%s/lnk", root); CHECK(symlink(out, p) == 0);
    CHECK(jk_fs_open_dir(p) == -1);
    CHECK(stat(out, &st) == 0 && (st.st_mode & 07777) == 0700);
    CHECK_EQ(jkiv_open_player_dirs(root, logs), 0);   /* idempotent */
    tmp_rm_rf(out);
    tmp_rm_rf(root);
}

int main(void)
{
    test_keys();
    make_package();
    RUN(exe_versions);
    RUN(compose_limits);
    RUN(play_flow);
    RUN(general_exe_drops_jkiv_vcfast);
    RUN(gtaiv_without_asi_loader);
    RUN(fusionfix_journal);
    RUN(fusionfix_cfg_anywhere);
    RUN(zolika_bike_fix);
    RUN(zolika_physics_sleep);
    RUN(vcfast_follows_the_package);
    RUN(journals_come_first);
    RUN(warm_caches);
    RUN(player_text_plain);
    RUN(release_badge);
    RUN(server_log_self_check);
    RUN(fps60_default_and_migration);
    RUN(many_engine_values);
    RUN(registry_repair);
    RUN(fastwait_switch);
    RUN(help_pages_fit);
    RUN(repair_section);
    RUN(save_import);
    RUN(set_aside_mods);
    RUN(player_dirs_open_for_ftp);
    RUN(missing_vc_requirements_block_play);
    RUN(r17_complete_edition_note);
    RUN(r17_asi_loader_install);
    RUN(r17_vc_loader_install);
    RUN(r17_saves_follow_addon);
    RUN(r17_ff_lay_on);
    RUN(r17_save_import_profiles);
    RUN(r17_cheat_toggle);
    RUN(r17_engine_lines);
    RUN(r17_plugin_warning);
    RUN(goldens);
    tmp_rm_rf(T);
    return jk_test_report("test_jkiv");
}
