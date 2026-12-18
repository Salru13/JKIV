/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/*
 * JKIV launcher: the seam to the title (JkivServices), the model the screens
 * draw, and the state machine. The UI calls no PS4 API; the title fills the
 * services and acts on the decision (restart into the composed profile).
 */
#ifndef JKIV_APP_H
#define JKIV_APP_H

#include <stddef.h>
#include <stdint.h>

#include "jk_release.h"
#include "jk_ui.h"
#include "jkiv_engine.h"
#include "jkiv_game.h"

enum {
    JK_PAD_UP = 0x10u, JK_PAD_RIGHT = 0x20u, JK_PAD_DOWN = 0x40u, JK_PAD_LEFT = 0x80u,
    JK_PAD_L1 = 0x400u, JK_PAD_R1 = 0x800u,
    JK_PAD_TRIANGLE = 0x1000u, JK_PAD_CIRCLE = 0x2000u, JK_PAD_CROSS = 0x4000u, JK_PAD_SQUARE = 0x8000u
};

typedef struct JkivServices {
    void *ctx;
    int (*present)(void *ctx, const JkFrame *frame);          /* required */
    int (*pad)(void *ctx, uint32_t *held, uint32_t *pressed);  /* may be NULL */
    int (*should_quit)(void *ctx);                             /* may be NULL */
    uint64_t (*now_ns)(void *ctx);                             /* required */
    void (*sleep_us)(void *ctx, uint32_t us);                  /* required */
    int (*wall_time)(void *ctx, char *out, size_t cap);        /* "YYYY-MM-DD_HHMM", may be NULL */
    void (*screen)(void *ctx, const char *name);               /* may be NULL */
    void (*log)(void *ctx, const char *line);                  /* may be NULL */
    long long (*free_bytes)(void *ctx, const char *path);      /* may be NULL */
    const char *product_root;     /* /data/JKIV */
    const char *system_root;      /* /data/JKIV/System (the Wine library root) */
    const char *logs_dir;         /* /data/JKIV/Logs */
    const char *files_dir;        /* /app0/jkiv-files */
    const char *const *app_roots; /* where seed "app:" entries resolve (e.g. "/app0") */
    int napp_roots;
    const char *usb_dir;          /* a USB drive's root, or NULL */
    const char *build_id;         /* internal build id ("JKIV 1.00 r13"): logs and support bundle only, never on screen */
    const unsigned char *release_pk; /* the release key; NULL: JK_RELEASE_PK (tests pass their own) */
    const char *local_user;       /* the PS4 user name, masked in bundles; may be NULL */
    const char *console_model;    /* "PS4" / "PS4 Pro" / NULL (unknown) */
    const char *start_failure;    /* the last PLAY died before the first frame: its note, else NULL */
    int failed_game;              /* that start's game (JKIV_GTAIV / JKIV_VC) */
} JkivServices;

typedef enum JkivScreen {
    JKS_HOME = 0, JKS_SETTINGS, JKS_LOGS, JKS_FF, JKS_FOLDER, JKS_ABOUT, JKS_HELP, JKS_FAILED, JKS_SETUP, JKS_MESSAGE, JKS_REPAIR
} JkivScreen;

enum { JKIV_HOME_PLAY = 0, JKIV_HOME_SETTINGS, JKIV_HOME_HELP, JKIV_HOME_COUNT };
enum { JKIV_SET_FPS = 0, JKIV_SET_HUD, JKIV_SET_CHEATS, JKIV_SET_FF, JKIV_SET_LOGS, JKIV_SET_FOLDER, JKIV_SET_REPAIR, JKIV_SET_ABOUT, JKIV_SET_COUNT };
enum { JKIV_REP_FILES = 0, JKIV_REP_REBUILD, JKIV_REP_REMOVE, JKIV_REP_COUNT };
enum { JKIV_LOG_ENABLE = 0, JKIV_LOG_CLEAR, JKIV_LOG_BUNDLE, JKIV_LOG_COUNT };
enum { JKIV_FF_NONE = 0, JKIV_FF_JKIV, JKIV_FF_YOURS };
enum { JKIV_INST_NONE = 0, JKIV_INST_OK, JKIV_INST_UPDATE };

typedef struct JkivGameView {
    int found;                /* 1 found, 0 none, -1 two spellings */
    char dir[256], other[256];
    JkivExe exe;
    int req_missing;          /* VC: JKIV_REQ_* bits */
    int no_asi_loader;        /* any image: no xlive.dll / dinput8.dll, so FusionFix (and vcfast) cannot load */
    int loader_missing;       /* GTA IV 1.0.8.0: no ASI loader and JKIV will not put one, the extra patches cannot load */
    int iv_req;               /* r17: GTA IV 1.0.8.0 requirements, JKIV_IVREQ_* bits (XLivelessAddon missing) */
    int xla_put;              /* r17: PLAY puts JKIV's XLivelessAddon.asi (+ ini) into plugins/: the folder has none */
    int loader_put;           /* r17: PLAY puts JKIV's ASI loader (xlive.dll) in: the exe imports it, no loader is there */
    char plugins_warn[240];   /* r17: plugins known to crash on PS4 still in the folder (root, plugins/, scripts/), "" none */
    char aside_warn[240];     /* r17: the r14 set-aside plugins still in the folder (moved at the next PLAY), "" none */
    char other_loader[64];    /* r17: another Ultimate ASI Loader beside xlive.dll (its file name), "" none */
    int installed;            /* JKIV_INST_* */
    int ff;                   /* JKIV_FF_* */
    int ff_shipped;           /* this package has FusionFix files for the game */
    int set_aside;            /* r14: mods JKIV moved out of the game folder (not supported on PS4), still kept aside */
    int fps60, hud;           /* the player's choices */
} JkivGameView;

typedef struct JkivModel {
    JkivScreen screen, back;
    int active;                       /* JKIV_GTAIV / JKIV_VC */
    int focus, set_focus, log_focus, ff_focus, help_page;
    int repair_focus, repair_confirm;  /* REPAIR: the action, 1 while its "Are you sure?" shows */
    JkivGameView g[JKIV_NGAMES];
    int logs_on;
    int cheats_on;                    /* r17: SETTINGS > CHEAT MENU (L3+R3), both games, default off */
    int log_files; long long log_bytes;
    char msg_head[64], msg[700];      /* MESSAGE screen / result lines */
    int msg_bad;
    int bundle_state;                 /* 0 none, 1 saved, -1 failed */
    char bundle_dir[256]; int bundle_usb;
    int prog_done, prog_total;        /* SETUP */
    char prog_what[64];
    const char *build_id, *failure;
    int failed_game;
    char engine_name[64], engine_id[40];
    int server_log_missing;       /* the last PLAY with logs on left no dxn_server.txt */
    char sums[64];                /* "engine set <sha8>, seed <sha8>" (About, support bundle) */
    char build_line[160];         /* build_id + sums: the support bundle's build line */
    int cap_fps30, cap_fps60, cap_hud, cap_logs, cap_cheats;
    char comp[8][2][48];              /* ABOUT: component name + sha8 */
    int ncomp;
    int siren;
    JkRelease release;                /* the Official Build badge and About (jk_release.h) */
} JkivModel;

typedef struct JkivDecision {
    int start;                /* 1: start the game below; 0: leave to the console's home */
    int game;
    int fps60;
    char profile_id[32];      /* jkiv-gtaiv / jkiv-vc */
    char exe[320];            /* Z:\data\JKIV\GTAIV\GTAIV.exe */
} JkivDecision;

typedef struct JkivApp {
    JkivModel m;
    const JkivServices *s;
    JkivEngine eng;
    int eng_ok;
    char eng_why[200];
    JkFrame *frame;
    int done;
    JkivDecision dec;
} JkivApp;

int jkiv_app_init(JkivApp *a, const JkivServices *s, JkFrame *frame);
int jkiv_app_press(JkivApp *a, uint32_t pressed);
void jkiv_app_free(JkivApp *a);
/* the whole PLAY preparation (install when needed + compose); 0 ok -> a->dec filled */
int jkiv_app_prepare_play(JkivApp *a, int game, char *why, size_t cap);
int jkiv_run(const JkivServices *s, JkivDecision *out);
void jkiv_release(void);

/* screens (jkiv_screens.c) */
void jkiv_draw(JkFrame *f, const JkivModel *m);
/* HELP: the page count, and for one page the lowest pixel row and rightmost column its text and folder tree
 * reach (0: fits above the footer and inside the right margin; -1: no such page or it overflows). */
/* REPAIR actions (SETTINGS > REPAIR; each ends on the MESSAGE screen). repair: files put back (-1: not set up);
 * rebuild: 0 ok; remove: changes taken out (0: none). */
int jkiv_app_repair(JkivApp *a, int g);
/* your own saves: SGTA* files in <product_root>/Import/<GTAIV|VC> go to the folder with the game's newest save (a
 * different file there is backed up first) and leave Import; > 0 imported (MESSAGE shown), 0 none waiting,
 * -2 waiting but the game has no save folder yet (save once in the game), -1 failed (MESSAGE shown) */
int jkiv_app_import_saves(JkivApp *a, int g);
int jkiv_app_rebuild_prefix(JkivApp *a, int g);
/* r14: the mods that stop the game on PS4 (jkiv_app.c SET_ASIDE, in the game folder or plugins/, any letter case) move to
 * <system_root>/backup/<g>/set-aside/ (journal games/<g>/set-aside.txt); returns how many moved now (names in list),
 * -1 when one could not be moved. Never deletes. */
int jkiv_app_set_aside(JkivApp *a, int g, char *list, size_t cap);
/* puts them back where they were (a path that has a file again keeps its set-aside copy); returns how many */
int jkiv_app_restore_set_aside(JkivApp *a, int g);
int jkiv_app_remove_changes(JkivApp *a, int g);
int jkiv_help_pages(void);
int jkiv_help_fit(int page, int *bottom, int *right);
const char *jkiv_screen_name(JkivScreen s);

/* folder layout under product_root (idempotent; makes nothing outside it) */
int jkiv_layout_make(const char *product_root, const char *system_root, const char *logs_dir);
/* r15: product_root, each game folder (+ its plugins/), Import/ (+ per game) and logs_dir
 * get mode 0777 so FTP can upload, rename and delete there. Returns how many failed. */
int jkiv_open_player_dirs(const char *product_root, const char *logs_dir);

#endif
