/* SPDX-License-Identifier: LGPL-2.1-or-later */
#if __has_include("jk_build.h")
#include "jk_build.h"
#endif
#ifndef JKIV_BUILD_ID
#define JKIV_BUILD_ID "JKIV 1.01"
#endif
/* Copyright 2026 XxXJoker13XxX and contributors */
/*
 * JKIV title: the launcher's host services, included by
 * prospero/native/wine64_main.c of the title tree native298-package277
 * (title-jkiv.patch). It uses that file's statics: now_ns, leave_to_home,
 * restart_title, launch, runtime_roots, pad_open_map, PS5LOG_LOG.
 *
 * Everything lives under /data/JKIV (design rev 6): the Wine library root is
 * /data/JKIV/System (profiles/, prefixes/<game>/, engine/, cache/), the logs
 * go to /data/JKIV/Logs, the games are /data/JKIV/GTAIV and /data/JKIV/VC.
 * PLAY composes System/profiles/jkiv-<game>.profile and restarts the title
 * into it; when the game ends Wine exits and the title comes back here.
 * Nothing is written under /data/prospero-win.
 */
#include "jkiv_app.h"
#include "jk_host.h"
#include "jk_strings.h"

#define JK_TITLE_LOGS_ROOT JK_TITLE_PRODUCT_ROOT "/Logs"

/* ---- folders ------------------------------------------------------------ */

static int jk_layout_done;

/* Every title start, right after the /data grant and before the session log opens. */
static void jk_title_layout(void)
{
    int rc = jkiv_layout_make(JK_TITLE_PRODUCT_ROOT, JK_TITLE_DATA_ROOT, JK_TITLE_LOGS_ROOT);
    jk_layout_done = 1;
    PS5LOG_LOG("JKIV layout root=%s rc=%d", JK_TITLE_PRODUCT_ROOT, rc);
}

/* ---- services ----------------------------------------------------------- */

typedef struct JkHost {
    PwVideoOutPs5 video;
    PwPadPs5 pad;
    PwPadPs5Ops pad_ops;
    int pad_status, ops_ok;
    uint64_t pad_tried;
} JkHost;

static int jk_host_present(void *ctx, const JkFrame *f)
{
    JkHost *h = ctx;
    const PwPresentView view = { f->pixels, f->width, f->height, f->stride, f->stride * f->height };
    int rc = pw_videoout_ps5_present(&h->video, &view);
    (void)sceGnmSubmitDone();
    return rc == PW_OK ? 0 : -1;
}

static int jk_host_pad(void *ctx, uint32_t *held, uint32_t *pressed)
{
    JkHost *h = ctx;
    *held = *pressed = 0;
    if (h->pad_status != PW_OK) {
        uint64_t now = now_ns();
        /* No controller signed in yet: try again every 2 s. */
        if (!h->ops_ok || now - h->pad_tried < 2000000000ull) return -1;
        h->pad_tried = now;
        h->pad_status = pw_pad_ps5_open(&h->pad, &h->pad_ops, pad_open_map,
                                        sizeof(pad_open_map) / sizeof(pad_open_map[0]));
        if (h->pad_status != PW_OK) return -1;
    }
    if (pw_pad_ps5_read(&h->pad) != PW_OK) return -1;
    *held = h->pad.core.previous_buttons;
    *pressed = h->pad.core.pressed_edges;
    return 0;
}

static uint64_t jk_host_now(void *ctx) { (void)ctx; return now_ns(); }
static void jk_host_sleep(void *ctx, uint32_t us) { (void)ctx; usleep(us); }

static int jk_host_wall(void *ctx, char *out, size_t cap)
{
    struct timespec ts;
    (void)ctx;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return -1;
    return jk_host_stamp((long long)ts.tv_sec, out, cap);
}

/* Free space (JK4SPEED's probe: fstatfs on a directory fd, then statfs). <0 unknown. */
extern int _fstatfs(int fd, void *buf);
extern int jk_libc_statfs(const char *path, void *buf) __asm__("statfs");
static int jk_host_fstatfs_dir(void *ctx, const char *path, void *buf, size_t cap, int *err)
{
    int fd, rc;
    (void)ctx; (void)cap;
    errno = 0;
    if ((fd = open(path, O_RDONLY | O_DIRECTORY)) < 0) { *err = errno; return -1; }
    rc = _fstatfs(fd, buf);
    *err = rc == 0 ? 0 : errno;
    close(fd);
    return rc;
}
static int jk_host_statfs_path(void *ctx, const char *path, void *buf, size_t cap, int *err)
{
    int rc;
    (void)ctx; (void)cap;
    errno = 0;
    rc = jk_libc_statfs(path, buf);
    *err = errno;
    return rc;
}
static void jk_host_log(void *ctx, const char *line);
static long long jk_host_free_bytes(void *ctx, const char *path)
{
    static JkFreeProbe probe = { jk_host_fstatfs_dir, jk_host_statfs_path, jk_host_log, NULL, 0 };
    probe.ctx = ctx;
    return jk_host_free_probe(&probe, path);
}

static void jk_host_log(void *ctx, const char *line)
{
    (void)ctx;
    PS5LOG_LOG("JKIV %s", line);
}

static void jk_host_screen(void *ctx, const char *name)
{
    (void)ctx;
    PS5LOG_LOG("JKIV screen=%s", name);
}

/* Runs the JKIV launcher until PLAY (restarts into the game) or close
 * (leaves to the console's home). Does not return. */
static void jk_title_launcher(void)
{
    static JkHost host;
    static char files_dir[200];
    static const char *app_roots[8];
    static const char *const usb_roots[] = { "/mnt/usb0", "/mnt/usb1", NULL };
    static JkivDecision decision;
    static JkivServices s;
    int napp = 0;

    memset(&s, 0, sizeof(s));
    if (!jk_layout_done) jk_title_layout();
    for (size_t i = 0; i < sizeof(runtime_roots) / sizeof(runtime_roots[0]); i++) {
        char probe[240];
        if (napp < 8) app_roots[napp++] = runtime_roots[i];
        snprintf(probe, sizeof(probe), "%s/jkiv-files/engines/engines.ini", runtime_roots[i]);
        if (!files_dir[0] && access(probe, R_OK) == 0) snprintf(files_dir, sizeof(files_dir), "%s/jkiv-files", runtime_roots[i]);
    }
    int video_status = pw_videoout_ps5_open(&host.video);
    host.ops_ok = pw_pad_ps5_platform_ops(&host.pad_ops) == PW_OK;
    host.pad_status = host.ops_ok ? pw_pad_ps5_open(&host.pad, &host.pad_ops, pad_open_map,
                                                    sizeof(pad_open_map) / sizeof(pad_open_map[0]))
                                  : PW_ERR_STATE;
    host.pad_tried = now_ns();
    const char *usb = jk_host_first_dir(usb_roots);
    PS5LOG_LOG("JKIV launcher open video=%s pad=%s files=%s usb=%s cycle=%u", pw_result_name(video_status),
               pw_result_name(host.pad_status), files_dir[0] ? files_dir : "-", usb ? usb : "-",
               (unsigned)launch.cycle);
    s.ctx = &host;
    s.present = jk_host_present;
    s.pad = jk_host_pad;
    s.now_ns = jk_host_now;
    s.sleep_us = jk_host_sleep;
    s.wall_time = jk_host_wall;
    s.screen = jk_host_screen;
    s.log = jk_host_log;
    s.free_bytes = jk_host_free_bytes;
    s.product_root = JK_TITLE_PRODUCT_ROOT;
    s.system_root = JK_TITLE_DATA_ROOT;
    s.logs_dir = JK_TITLE_LOGS_ROOT;
    s.files_dir = files_dir[0] ? files_dir : "/app0/jkiv-files";   /* missing: E401 "app damaged" */
    s.app_roots = app_roots;
    s.napp_roots = napp;
    s.usb_dir = usb;
    s.build_id = JKIV_BUILD_ID;   /* "JKIV 1.00 r<N>" (build_title.sh JK_BUILD) */
    /* the console's local user name: the support bundle masks it in every collected file (design 10).
     * The pad's open owns UserService init; the name comes from the foreground user only. */
    static PwBlurName local_name;
    if (pw_blur_name_from_orbis(NULL, 0, &local_name) == 1 && local_name.source == PW_BLUR_NAME_LOCAL && local_name.utf8[0])
        s.local_user = local_name.utf8;
    /* the last PLAY never reached the game's first frame: say so (jk_session.h) */
    static char failed_note[96];
    if (jk_session_take_failure(JK_TITLE_DATA_ROOT, failed_note, sizeof(failed_note))) {
        s.start_failure = "The game stopped before its first picture.";
        s.failed_game = strstr(failed_note, "game=vc") ? JKIV_VC : JKIV_GTAIV;
        PS5LOG_LOG("JKIV previous start failed (%s)", failed_note);
    }

    int rc = video_status == PW_OK ? jkiv_run(&s, &decision) : -1;
    if (host.pad_status == PW_OK) (void)pw_pad_ps5_close(&host.pad);
    if (video_status == PW_OK) (void)pw_videoout_ps5_close(&host.video);
    if (rc != 0) {
        PS5LOG_LOG("JKIV launcher run=%d video=%s", rc, pw_result_name(video_status));
        leave_to_home("jkiv-launcher-no-display");
    }
    if (!decision.start) leave_to_home("jkiv-launcher-close");
    jk_loader_release();
    jkiv_release();
    static PwWineApp game;
    game = (PwWineApp){ decision.profile_id, "JKIV", "", decision.exe };
    PS5LOG_LOG("JKIV start profile=%s exe=%s fps=%d", game.id, game.executable, decision.fps60 ? 60 : 30);
    {
        char note[80], stamp[32] = "";
        (void)jk_host_wall(NULL, stamp, sizeof(stamp));
        snprintf(note, sizeof(note), "game=%s fps=%d at %s", decision.game == JKIV_VC ? "vc" : "gtaiv",
                 decision.fps60 ? 60 : 30, stamp[0] ? stamp : "?");
        if (jk_session_starting(JK_TITLE_DATA_ROOT, note) != 0) PS5LOG_LOG("JKIV starting marker not written");
    }
    restart_title(&game, launch.cycle, "jkiv-play");
    /* the restart did not happen: back to the launcher, whose start marker shows "The game didn't start" */
    PS5LOG_LOG("JKIV restart into the game failed: back to the launcher");
    pw_diagnostics_resume();
    jk_title_launcher();
}
