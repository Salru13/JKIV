/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* JKIV screens: pure drawing from the model (design section 3). */
#include "jkiv_app.h"
#include "jk_art.h"
#include "jk_strings.h"

#include <stdio.h>
#include <string.h>

enum { X0 = 120, X1 = 1800, PANEL_Y = 210, PANEL_H = 400, MID = 960 };

static uint32_t side_rgb(int g) { return g == JKIV_VC ? JK_RGB_NEON : JK_RGB_STEEL; }

/* word-wrapped text; returns the y below it */
static int wrap_text(JkFrame *f, JkFont font, int x, int y, int w, const char *text, uint32_t rgb)
{
    int lh = jk_font_line_height(font);
    char line[512] = "", word[256];
    const char *p = text;
    while (*p) {
        if (*p == '\n') {
            jk_text(f, font, x, y, line, rgb); y += lh; line[0] = 0; p++; continue;
        }
        size_t n = strcspn(p, " \n");
        if (n >= sizeof word) n = sizeof word - 1;
        memcpy(word, p, n); word[n] = 0;
        p += n;
        char trial[800];
        snprintf(trial, sizeof trial, "%s%s%s", line, line[0] ? " " : "", word);
        if (line[0] && jk_text_width(font, trial) > w) {
            jk_text(f, font, x, y, line, rgb); y += lh;
            jkiv_cpy(line, sizeof line, word);
        } else {
            jkiv_cpy(line, sizeof line, trial);
        }
        if (*p == ' ') p++;
    }
    if (line[0]) { jk_text(f, font, x, y, line, rgb); y += lh; }
    return y;
}


/* the hint line: "<glyph> Label   <glyph> Label"; known glyphs are drawn as pad buttons */
static void hints_line(JkFrame *f, int x, int y, const char *hints)
{
    static const struct { const char *g; JkButton b; } G[] = {
        { JK_K_CROSS, JK_BTN_CROSS }, { JK_K_CIRCLE, JK_BTN_CIRCLE }, { JK_K_SQUARE, JK_BTN_SQUARE },
        { JK_K_TRIANGLE, JK_BTN_TRIANGLE }, { "ââ¶", JK_BTN_LEFTRIGHT },
        { "â²â¼", JK_BTN_UPDOWN },
    };
    const char *p = hints;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        for (size_t i = 0; i < sizeof G / sizeof G[0]; i++) {
            size_t n = strlen(G[i].g);
            if (!strncmp(p, G[i].g, n)) { jk_button_glyph(f, x, y + 2, 34, G[i].b); x += 44; p += n; while (*p == ' ') p++; break; }
        }
        const char *end = strstr(p, "   ");
        size_t n = end ? (size_t)(end - p) : strlen(p);
        char word[128];
        if (n >= sizeof word) n = sizeof word - 1;
        memcpy(word, p, n); word[n] = 0;
        jk_text(f, JK_FONT_HINT, x, y, word, JK_RGB_SMOKE);
        x += jk_text_width(JK_FONT_HINT, word) + 40;
        p += n;
    }
}

static void chrome(JkFrame *f, const JkivModel *m, const char *hints)
{
    jk_background(f);
    jk_fill_alpha(f, 0, 0, JK_W, JK_H, JK_RGB_INK, 90);
    jk_wordmark(f, X0, 60, JK_FONT_MENU);
    /* r13: "Official Build by ..." only for a verified signed package, with a green dot; else "Unofficial build" */
    int official = m->release.state == JK_REL_OFFICIAL;
    const char *badge = official ? JK_S_BADGE_OFFICIAL : JK_S_BADGE;
    int bw = jk_text_width(JK_FONT_HINT, badge), dot = official ? 34 : 0;
    jk_plate(f, X1 - bw - 40 - dot, 70, bw + 40 + dot, 52, JK_RGB_ASPHALT, 200);
    if (official) jk_plate(f, X1 - bw - 20 - dot, 88, 16, 16, JK_RGB_OK, 255);
    jk_text(f, JK_FONT_HINT, X1 - bw - 20, 80, badge, official ? JK_RGB_CHALK : JK_RGB_SMOKE);
    jk_fill_alpha(f, 0, JK_H - 96, JK_W, 96, JK_RGB_INK, 200);
    if (hints) hints_line(f, X0, JK_H - 72, hints);
    /* owner r13: only the version, never the internal build id (rNN), on screen */
    jk_text(f, JK_FONT_HINT, X1 - jk_text_width(JK_FONT_HINT, JK_S_VERSION), JK_H - 72, JK_S_VERSION, JK_RGB_SMOKE);
}

static void heading(JkFrame *f, const char *t, const char *side, int g)
{
    jk_text(f, JK_FONT_HEAD, X0, 180, t, JK_RGB_CHALK);
    if (side) {
        int w = jk_text_width(JK_FONT_HEAD, t);
        jk_text(f, JK_FONT_HEAD, X0 + w + 24, 180, side, side_rgb(g));
    }
}

static void row(JkFrame *f, int y, int focus, uint32_t accent, const char *label, const char *value, int siren)
{
    int h = 72;
    if (focus) {
        jk_plate(f, X0 - 20, y - 8, 1100, h, JK_RGB_ASPHALT, 230);
        jk_fill(f, X0 - 20, y - 8, 8, h, accent);
        (void)siren;
    }
    jk_text(f, JK_FONT_HEAD, X0 + 10, y, label, focus ? JK_RGB_CHALK : JK_RGB_SMOKE);
    if (value) jk_text(f, JK_FONT_HEAD, X0 + 1060 - jk_text_width(JK_FONT_HEAD, value), y, value, focus ? accent : JK_RGB_SMOKE);
}

static void seg2(char *out, size_t cap, const char *a, const char *b, int second)
{
    snprintf(out, cap, second ? "%s   [%s]" : "[%s]   %s", second ? a : a, second ? b : b);
}

static const char *inst_text(const JkivGameView *v)
{
    if (v->exe.state != JKIV_EXE_OK) return NULL;
    return v->installed == JKIV_INST_OK ? JK_S_CHIP_READY : v->installed == JKIV_INST_UPDATE ? JK_S_CHIP_UPDATE : JK_S_CHIP_INSTALL;
}

static void panel(JkFrame *f, const JkivModel *m, int g)
{
    const JkivGameView *v = &m->g[g];
    int x = g == JKIV_GTAIV ? X0 : MID + 20, w = MID - 20 - X0;
    int act = m->active == g;
    jk_plate(f, x, PANEL_Y, w, PANEL_H, JK_RGB_INK, act ? 225 : 150);
    jk_fill(f, x, PANEL_Y, w, 8, act ? side_rgb(g) : JK_RGB_ASPHALT);
    int y = PANEL_Y + 34;
    jk_text(f, JK_FONT_MENU, x + 36, y, g == JKIV_GTAIV ? JK_S_G_IV : JK_S_G_VC, act ? JK_RGB_CHALK : JK_RGB_SMOKE);
    y += jk_font_line_height(JK_FONT_MENU) + 10;
    char t[200];
    int found = v->exe.state == JKIV_EXE_OK;
    jk_status_icon(f, x + 36, y + 6, 32, found ? JK_ICON_OK : JK_ICON_BAD);
    if (v->found == -1) snprintf(t, sizeof t, "Two game folders");
    else jkiv_cpy(t, sizeof t, found ? JK_S_CHIP_FOUND : v->exe.state == JKIV_EXE_BAD ? "Unsupported game file" : JK_S_CHIP_NOT_FOUND);
    jk_text(f, JK_FONT_BODY, x + 84, y, t, JK_RGB_CHALK);
    y += 56;
    if (found) {
        int extra = v->exe.recommended && !v->loader_missing;
        int ce = v->exe.complete_edition;   /* r17: an information chip (PLAY is never refused) */
        jk_status_icon(f, x + 36, y + 6, 32, extra ? JK_ICON_OK : JK_ICON_TODO);
        if (ce) snprintf(t, sizeof t, "%s \xC2\xB7 %s", v->exe.label, JK_S_CHIP_CE);
        else if (v->exe.recommended && v->loader_missing) snprintf(t, sizeof t, "%s \xC2\xB7 %s", v->exe.label, JK_S_CHIP_NEED_LOADER);
        else if (v->exe.recommended) snprintf(t, sizeof t, "%s  %s", v->exe.label, JK_S_CHIP_RECOMMENDED);
        else snprintf(t, sizeof t, "%s \xC2\xB7 %s", v->exe.label, JK_S_CHIP_GENERAL);
        jk_text(f, JK_FONT_BODY, x + 84, y, t, extra ? JK_RGB_OK : JK_RGB_CHALK);
        y += 56;
    }
    if (g == JKIV_GTAIV && v->iv_req) {   /* r17: a red requirement chip, like the VC requirements */
        jk_status_icon(f, x + 36, y + 6, 32, JK_ICON_BAD);
        jk_text(f, JK_FONT_BODY, x + 84, y, JK_S_IV_REQ_XLA, JK_RGB_RED_TEXT);
        y += 56;
    }
    if (g == JKIV_VC) {
        int miss = 0;
        for (int b = 1; b <= 8; b <<= 1) if (v->req_missing & b) miss++;
        jk_status_icon(f, x + 36, y + 6, 32, miss ? JK_ICON_BAD : JK_ICON_OK);
        if (miss) snprintf(t, sizeof t, JK_S_VC_REQ, 4 - miss);
        else jkiv_cpy(t, sizeof t, JK_S_VC_READY);
        jk_text(f, JK_FONT_BODY, x + 84, y, t, miss ? JK_RGB_RED_TEXT : JK_RGB_CHALK);
        y += 56;
    }
    const char *it = inst_text(v);
    if (it) {
        jk_status_icon(f, x + 36, y + 6, 32, v->installed == JKIV_INST_OK ? JK_ICON_OK : JK_ICON_PENDING);
        jk_text(f, JK_FONT_BODY, x + 84, y, it, JK_RGB_CHALK);
        y += 56;
    }
    snprintf(t, sizeof t, "%s \xC2\xB7 FPS/MS %s \xC2\xB7 %s", !m->cap_fps30 ? JK_S_FPS_AUTO : v->fps60 ? JK_S_FPS60 : JK_S_FPS30, v->hud ? JK_S_ON : JK_S_OFF,
             v->ff == JKIV_FF_JKIV ? JK_S_FF_JKIV : v->ff == JKIV_FF_YOURS ? JK_S_FF_YOURS : JK_S_FF_NONE);
    jk_text(f, JK_FONT_HINT, x + 36, PANEL_Y + PANEL_H - 56, t, JK_RGB_SMOKE);
}

static void draw_home(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, "\xE2\x97\x80\xE2\x96\xB6 Game   \xE2\x96\xB2\xE2\x96\xBC Choose   " JK_K_CROSS " Open   " JK_K_SQUARE " Rescan");
    panel(f, m, JKIV_GTAIV);
    panel(f, m, JKIV_VC);
    /* r17: one warning line for the chosen game in place of the line below (GAME FOLDER lists them all): plugins to
     * remove, then another ASI loader, then the plugins set aside at the next PLAY */
    const JkivGameView *av = &m->g[m->active];
    char w[320];
    w[0] = 0;
    if (av->plugins_warn[0]) snprintf(w, sizeof w, JK_S_CHIP_PLUGINS, av->plugins_warn);
    else if (av->other_loader[0]) snprintf(w, sizeof w, JK_S_CHIP_OTHER_UAL, av->other_loader);
    else if (av->aside_warn[0]) snprintf(w, sizeof w, JK_S_CHIP_ASIDE, av->aside_warn);
    if (w[0]) {
        wrap_text(f, JK_FONT_HINT, X0, PANEL_Y + PANEL_H + 18, X1 - X0, w, JK_RGB_RED_TEXT);
    } else if (m->active == JKIV_GTAIV && av->exe.state == JKIV_EXE_OK && !av->exe.recommended) {   /* r17: information only */
        wrap_text(f, JK_FONT_HINT, X0, PANEL_Y + PANEL_H + 18, X1 - X0, JK_S_NOTE_VERSION, JK_RGB_CHALK);
    } else {
        wrap_text(f, JK_FONT_HINT, X0, PANEL_Y + PANEL_H + 18, X1 - X0, JK_S_REC_LINE, JK_RGB_SMOKE);
    }
    static const char *const ITEMS[JKIV_HOME_COUNT] = { JK_S_H_PLAY, JK_S_H_SETTINGS, JK_S_H_HELP };
    int x = m->active == JKIV_GTAIV ? X0 : MID + 20;
    for (int i = 0; i < JKIV_HOME_COUNT; i++) {
        int y = 700 + i * 92;
        if (m->focus == i) {
            jk_plate(f, x - 20, y - 6, 620, 84, JK_RGB_ASPHALT, 230);
            jk_fill(f, x - 20, y - 6, 10, 84, side_rgb(m->active));
        }
        jk_text(f, JK_FONT_MENU, x + 10, y - 4, ITEMS[i], m->focus == i ? JK_RGB_CHALK : JK_RGB_SMOKE);
    }
}

static const char *set_label(int i)
{
    static const char *const L[JKIV_SET_COUNT] = { JK_S_SET_FPS, JK_S_SET_HUD, JK_S_SET_CHEATS, JK_S_SET_FF, JK_S_SET_LOGS, JK_S_SET_FOLDER, JK_S_SET_REPAIR, JK_S_SET_ABOUT };
    return L[i];
}

static const char *set_hint(const JkivModel *m, int i)
{
    const JkivGameView *v = &m->g[m->active];
    switch (i) {
    case JKIV_SET_FPS: return !m->cap_fps30 ? JK_S_FPS_AUTO_LONG : v->fps60 ? JK_S_HINT_FPS60 : JK_S_HINT_FPS30;
    case JKIV_SET_HUD: return JK_S_HINT_HUD;
    case JKIV_SET_CHEATS: return JK_S_HINT_CHEATS;
    case JKIV_SET_FF: return JK_S_HINT_FF;
    case JKIV_SET_LOGS: return JK_S_HINT_LOGS;
    case JKIV_SET_FOLDER: return JK_S_HINT_FOLDER;
    case JKIV_SET_REPAIR: return JK_S_HINT_REPAIR;
    default: return JK_S_HINT_ABOUT;
    }
}

static void draw_settings(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, "\xE2\x96\xB2\xE2\x96\xBC Choose   \xE2\x97\x80\xE2\x96\xB6 Change   " JK_K_CROSS " Open   " JK_K_CIRCLE " Back");
    heading(f, JK_S_SET_HEAD, m->active == JKIV_GTAIV ? JK_S_G_IV : JK_S_G_VC, m->active);
    const JkivGameView *v = &m->g[m->active];
    int y = 280;
    for (int i = 0; i < JKIV_SET_COUNT; i++) {
        if (i == JKIV_SET_FPS && !(m->cap_fps30 && m->cap_fps60)) continue;
        if (i == JKIV_SET_HUD && !m->cap_hud) continue;
        if (i == JKIV_SET_CHEATS && !m->cap_cheats) continue;
        char val[96] = "";
        const char *vp = NULL;
        if (i == JKIV_SET_FPS) { seg2(val, sizeof val, JK_S_FPS30, JK_S_FPS60, v->fps60); vp = val; }
        else if (i == JKIV_SET_HUD) { seg2(val, sizeof val, JK_S_OFF, JK_S_ON, v->hud); vp = val; }
        else if (i == JKIV_SET_CHEATS) { seg2(val, sizeof val, JK_S_OFF, JK_S_ON, m->cheats_on); vp = val; }
        else if (i == JKIV_SET_FF) vp = v->ff == JKIV_FF_JKIV ? JK_S_FF_JKIV : v->ff == JKIV_FF_YOURS ? JK_S_FF_YOURS : JK_S_FF_NONE;
        row(f, y, m->set_focus == i, side_rgb(m->active), set_label(i), vp, m->siren);
        y += 80;
    }
    wrap_text(f, JK_FONT_BODY, X0, 860, 1500, set_hint(m, m->set_focus), JK_RGB_SMOKE);
}

static void draw_logs(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, "\xE2\x96\xB2\xE2\x96\xBC Choose   " JK_K_CROSS " Select   " JK_K_CIRCLE " Back");
    heading(f, JK_S_LOGS_HEAD, NULL, 0);
    char val[64];
    seg2(val, sizeof val, JK_S_OFF, JK_S_ON, m->logs_on);
    row(f, 280, m->log_focus == 0, JK_RGB_SIREN_BLUE, JK_S_LOGS_ENABLE, m->cap_logs ? val : JK_S_OFF, m->siren);
    row(f, 366, m->log_focus == 1, JK_RGB_SIREN_BLUE, JK_S_LOGS_CLEAR, NULL, m->siren);
    row(f, 452, m->log_focus == 2, JK_RGB_SIREN_BLUE, JK_S_LOGS_BUNDLE, NULL, m->siren);
    char cnt[96], size[32];
    if (m->log_bytes >= 1024 * 1024) snprintf(size, sizeof size, "%.1f MB", (double)m->log_bytes / (1024.0 * 1024.0));
    else snprintf(size, sizeof size, "%lld KB", m->log_bytes / 1024);
    snprintf(cnt, sizeof cnt, JK_S_LOGS_COUNT, m->log_files, size);
    jk_text(f, JK_FONT_BODY, X0, 580, cnt, JK_RGB_SMOKE);
    const char *h = m->log_focus == 0 ? JK_S_LOGS_HINT_ENABLE : m->log_focus == 1 ? JK_S_LOGS_HINT_CLEAR : JK_S_LOGS_HINT_BUNDLE;
    wrap_text(f, JK_FONT_BODY, X0, 820, 1300, h, JK_RGB_SMOKE);
}

static void draw_ff(JkFrame *f, const JkivModel *m)
{
    const JkivGameView *v = &m->g[m->active];
    chrome(f, m, "\xE2\x96\xB2\xE2\x96\xBC Choose   " JK_K_CROSS " Select   " JK_K_CIRCLE " Back");
    heading(f, JK_S_FF_HEAD, m->active == JKIV_GTAIV ? JK_S_G_IV : JK_S_G_VC, m->active);
    const char *st = v->ff == JKIV_FF_JKIV ? JK_S_FF_JKIV : v->ff == JKIV_FF_YOURS ? JK_S_FF_YOURS : JK_S_FF_NONE;
    jk_text(f, JK_FONT_HEAD, X0, 270, st, side_rgb(m->active));
    const char *body = v->ff == JKIV_FF_JKIV ? JK_S_FF_BODY_JKIV : v->ff == JKIV_FF_YOURS ? JK_S_FF_BODY_YOURS : JK_S_FF_BODY_NONE;
    int y = wrap_text(f, JK_FONT_BODY, X0, 350, 1400, body, JK_RGB_CHALK);
    if (!v->ff_shipped) y = wrap_text(f, JK_FONT_BODY, X0, y + 10, 1400, JK_S_FF_NOT_SHIPPED, JK_RGB_SMOKE);
    if (v->no_asi_loader) y = wrap_text(f, JK_FONT_BODY, X0, y + 10, 1400, JK_S_FF_NEED_LOADER, JK_RGB_RED_TEXT);
    row(f, y + 50, m->ff_focus == 0, side_rgb(m->active), JK_S_FF_USE_JKIV, NULL, m->siren);
    row(f, y + 136, m->ff_focus == 1, side_rgb(m->active), JK_S_FF_USE_MINE, NULL, m->siren);
}

static void draw_folder(JkFrame *f, const JkivModel *m)
{
    const JkivGameView *v = &m->g[m->active];
    chrome(f, m, JK_K_CROSS " " JK_S_FOLDER_RESCAN "   " JK_K_CIRCLE " Back");
    heading(f, JK_S_FOLDER_HEAD, m->active == JKIV_GTAIV ? JK_S_G_IV : JK_S_G_VC, m->active);
    char t[600];
    jk_text(f, JK_FONT_HEAD, X0, 270, m->active == JKIV_GTAIV ? JK_S_DIR_GTAIV : JK_S_DIR_VC, JK_RGB_CHALK);
    int y = 350;
    snprintf(t, sizeof t, "Game file: %s", v->exe.label);
    jk_text(f, JK_FONT_BODY, X0, y, t, JK_RGB_CHALK); y += 56;
    if (v->exe.state == JKIV_EXE_OK) {
        jkiv_cpy(t, sizeof t, v->exe.recommended ? "Recommended version: the extra patches are used." : v->exe.complete_edition ? "JKIV runs GTA IV 1.0.8.0." : "Runs with the general patches. The recommended version is 1.0.8.0.");
        jk_text(f, JK_FONT_BODY, X0, y, t, v->exe.recommended ? JK_RGB_OK : JK_RGB_SMOKE); y += 56;
    }
    if (v->found == -1) { snprintf(t, sizeof t, JK_S_E205, v->dir, v->other); y = wrap_text(f, JK_FONT_BODY, X0, y, 1500, t, JK_RGB_RED_TEXT); }
    if (m->active == JKIV_VC && v->req_missing) {
        if (v->req_missing & JKIV_REQ_EXE) { jk_text(f, JK_FONT_BODY, X0, y, JK_S_REQ_EXE, JK_RGB_RED_TEXT); y += 50; }
        if (v->req_missing & JKIV_REQ_LOADER) { jk_text(f, JK_FONT_BODY, X0, y, JK_S_REQ_LOADER, JK_RGB_RED_TEXT); y += 50; }
        if (v->req_missing & JKIV_REQ_UPDATE) { jk_text(f, JK_FONT_BODY, X0, y, JK_S_REQ_UPDATE, JK_RGB_RED_TEXT); y += 50; }
    }
    if (m->active == JKIV_GTAIV && v->exe.state == JKIV_EXE_OK && !v->exe.recommended) y = wrap_text(f, JK_FONT_BODY, X0, y, 1500, JK_S_NOTE_VERSION, JK_RGB_CHALK);
    if (m->active == JKIV_GTAIV && v->iv_req) y = wrap_text(f, JK_FONT_BODY, X0, y, 1500, JK_S_E211, JK_RGB_RED_TEXT);
    if (v->plugins_warn[0]) {   /* r17: a warning only; JKIV moves nothing for it */
        snprintf(t, sizeof t, JK_S_CHIP_PLUGINS, v->plugins_warn);
        y = wrap_text(f, JK_FONT_BODY, X0, y + 10, 1500, t, JK_RGB_RED_TEXT);
    }
    if (v->aside_warn[0]) {     /* r14 moves these at PLAY */
        snprintf(t, sizeof t, JK_S_CHIP_ASIDE, v->aside_warn);
        y = wrap_text(f, JK_FONT_BODY, X0, y + 10, 1500, t, JK_RGB_RED_TEXT);
    }
    if (v->other_loader[0]) {
        snprintf(t, sizeof t, JK_S_CHIP_OTHER_UAL, v->other_loader);
        y = wrap_text(f, JK_FONT_BODY, X0, y + 10, 1500, t, JK_RGB_RED_TEXT);
    }
    if (v->set_aside > 0) {
        snprintf(t, sizeof t, JK_S_ASIDE_FOLDER, v->set_aside, v->set_aside == 1 ? "" : "s", m->active == JKIV_GTAIV ? "gtaiv" : "vc");
        y = wrap_text(f, JK_FONT_BODY, X0, y + 10, 1500, t, JK_RGB_SMOKE);
    }
    wrap_text(f, JK_FONT_BODY, X0, y + 30, 1500, JK_S_FOLDER_COPY, JK_RGB_SMOKE);
}

/* About, right column: the release state (OFFICIAL RELEASE / UNOFFICIAL BUILD / CHANGED FILES) */
static int about_release(JkFrame *f, const JkRelease *r)
{
    enum { RX = 1000, RW = X1 - 1000 };
    const char *head = r->state == JK_REL_OFFICIAL ? JK_S_A_OFFICIAL : r->state == JK_REL_CHANGED ? JK_S_A_CHANGED : JK_S_A_UNOFFICIAL;
    const char *body = r->state == JK_REL_OFFICIAL ? JK_S_A_OFFICIAL_B : r->state == JK_REL_CHANGED ? JK_S_A_CHANGED_B : JK_S_A_UNOFFICIAL_B;
    uint32_t hc = r->state == JK_REL_OFFICIAL ? JK_RGB_OK : JK_RGB_RED_TEXT;
    jk_text(f, JK_FONT_HEAD, RX, 270, head, hc);
    int y = wrap_text(f, JK_FONT_BODY, RX, 350, RW, body, JK_RGB_CHALK) + 10;
    char t[160];
    if (r->state == JK_REL_UNOFFICIAL) y = wrap_text(f, JK_FONT_BODY, RX, y, RW, r->reason ? r->reason : JK_S_A_NO_SIG, JK_RGB_SMOKE);
    if (r->state == JK_REL_CHANGED && r->changed > 0) {
        snprintf(t, sizeof t, "%d file%s differ%s from the signed list.", r->changed, r->changed == 1 ? "" : "s", r->changed == 1 ? "s" : "");
        y = wrap_text(f, JK_FONT_BODY, RX, y, RW, t, JK_RGB_SMOKE);
    }
    y += 10;
    if (r->state != JK_REL_UNOFFICIAL) {
        snprintf(t, sizeof t, "%s: %s (ID %s)", JK_S_A_SIGNED, r->key_label ? r->key_label : "JKIV release key", r->key_id ? r->key_id : "?");
        y = wrap_text(f, JK_FONT_BODY, RX, y, RW, t, JK_RGB_SMOKE);
    }
    if (r->state == JK_REL_OFFICIAL) {
        snprintf(t, sizeof t, "%s: %s", JK_S_A_OFFICIAL_ROW, JK_S_OFFICIAL_URL);
        return wrap_text(f, JK_FONT_BODY, RX, y, RW, t, JK_RGB_CHALK);
    }
    return wrap_text(f, JK_FONT_BODY, RX, y, RW, JK_S_A_GET, JK_RGB_CHALK);
}

static void draw_about(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, JK_K_CIRCLE " Back");
    heading(f, JK_S_ABOUT_HEAD, NULL, 0);
    jk_text(f, JK_FONT_HEAD, X0, 270, JK_S_VERSION, JK_RGB_CHALK);
    int rb = about_release(f, &m->release);
    char t[200];
    snprintf(t, sizeof t, "%s: %s", JK_S_ABOUT_ENGINE, m->engine_name);
    jk_text(f, JK_FONT_BODY, X0, 350, t, JK_RGB_CHALK);
    jk_text(f, JK_FONT_BODY, X0, 400, m->sums, JK_RGB_SMOKE);
    int y = 470;
    for (int i = 0; i < m->ncomp; i++, y += 50) {
        jk_text(f, JK_FONT_BODY, X0 + 20, y, m->comp[i][0], JK_RGB_SMOKE);
        jk_text(f, JK_FONT_BODY, X0 + 400, y, m->comp[i][1], JK_RGB_CHALK);
    }
    wrap_text(f, JK_FONT_BODY, X0, (y > rb ? y : rb) + 30, 1500, JK_S_ABOUT_LICENCES, JK_RGB_SMOKE);
}

/* ---- HELP (r11, owner: a complete help of 8 pages) ---------------------------------------------
 * Each page: a short body (left column) and, where it fits, a folder tree (right column). Tree lines are
 * "<depth>|<name>|<note>". Text stays neutral (the package word check applies). */
typedef struct HelpPage { const char *title; int side; const char *body; const char *tree; } HelpPage;

static const HelpPage HELP[] = {
    { "QUICK START", JKIV_GTAIV,
      "1. Install the JKIV package and open JKIV once: it makes its folders.\n"
      "2. Copy your own game folder to the PS4 with FTP: GTA IV to /data/JKIV/GTAIV, Vice City Nextgen to /data/JKIV/VC.\n"
      "3. Open JKIV. A panel shows Ready when its game is found.\n"
      "4. Choose the game with left / right and press PLAY. The first start of each game takes a few minutes.",
      "0|/data/JKIV/|\n1|GTAIV/|your GTA IV\n1|VC/|your Vice City Nextgen" },
    { "FOLDERS", JKIV_GTAIV,
      "JKIV keeps everything in /data/JKIV. Each game goes in its own folder with GTAIV.exe directly inside it, not in a "
      "folder inside a folder. Names on the PS4 are case-sensitive: use GTAIV and VC exactly, and keep one copy only.\n"
      "Free space: the game itself plus about 1 GB for JKIV's files, caches and logs.\n"
      "System holds JKIV's own files: do not edit or delete them.",
      "0|/data/JKIV/|\n1|GTAIV/|GTA IV, GTAIV.exe here\n1|VC/|Vice City Nextgen\n1|Logs/|logs, support bundles\n"
      "1|System/|JKIV only: do not edit\n2|prefixes/|Windows side, saves\n2|cache/|shader caches\n2|games/|your settings" },
    { "GTA IV", JKIV_GTAIV,
      "JKIV runs GTA IV 1.0.8.0: the tested version, with the extra patches (a smoother city, fewer hitches). Older "
      "versions start with the general patches; the Complete Edition is not supported.\n"
      "1.0.8.0 needs an ASI loader (xlive.dll) and XLivelessAddon (plugins). PLAY lays JKIV's copies on; a different "
      "file of yours is backed up first and REMOVE JKIV PATCHES puts it back.\n"
      "FusionFix 4.0.5 is included: SETTINGS > FUSIONFIX picks JKIV's copy or your own.",
      "0|/data/JKIV/GTAIV/|\n1|GTAIV.exe|1.0.8.0 recommended\n1|xlive.dll|ASI loader\n1|pc/|game data\n1|common/|game data" },
    { "VICE CITY NEXTGEN", JKIV_VC,
      "Vice City Nextgen runs on its own GTA IV 1.0.8.0 copy. On your PC, in this order: apply VC Nextgen, then "
      "VCANGE 7.0.1, then run its cleanup step.\n"
      "Copy the finished folder to /data/JKIV/VC. Your GTA IV folder stays as it is.\n"
      "The right panel on the home screen lists what is still missing (game file, ASI loader, update).\n"
      "Plugins that do not run on PS4 (IVSDKDotNet, discord_rpc, ZMenuIV and a few more) are set aside at PLAY, never "
      "deleted: SETTINGS > RE-PATCH > REMOVE JKIV PATCHES puts them back. The home screen warns about ScriptHook and "
      ".NET plugins it finds; remove them yourself.",
      "0|/data/JKIV/VC/|\n1|GTAIV.exe|1.0.8.0\n1|xlive.dll|ASI loader\n1|...|the rest of the folder" },
    { "SETTINGS", JKIV_GTAIV,
      JK_S_FPS_AUTO_LONG ".\n"
      "SHOW FPS / MS: the frame rate and frame time in the top right corner.\n"
      "CHEAT MENU (L3+R3): the JKIV Cheat Menu in both games, off by default.\n"
      "FUSIONFIX: JKIV's copy or your own. With your own, JKIV only sets its frame limit to Off.\n"
      "LOGS & SUPPORT: logs are off by default. They write to the disk while you play, so off is a little faster: "
      "turn them on only to find a problem.",
      NULL },
    { "SAVES & UPDATES", JKIV_GTAIV,
      "Saves are the files named SGTA4... Plain GTA IV keeps them on its Windows side (the tree). With XLivelessAddon, "
      "as in VCANGE, they are in the game folder, in Profiles.\n"
      "To use your own saves: copy them to /data/JKIV/Import/GTAIV (or VC) and press PLAY. They go next to your newest "
      "save, so save once in the game first; a save they replace is kept in System/backup. To take saves out, copy "
      "them from these folders with FTP.\n"
      "A new JKIV package keeps your settings, saves and caches. The first start after it may hitch for a few minutes.",
      "0|/data/JKIV/|\n1|Import/GTAIV/|your GTA IV saves in\n1|Import/VC/|your VC saves in\n1|VC/Profiles/|VC Nextgen saves\n"
      "1|System/prefixes/gtaiv/|GTA IV saves:\n2|drive_c/users/jkivhost/|\n3|AppData/Local/|\n4|Rockstar Games/GTA IV/|\n"
      "5|savegames/user_<id>/|SGTA4... files" },
    { "TROUBLESHOOTING", JKIV_GTAIV,
      "Game not found: check the folder name (GTAIV or VC, case matters) and that GTAIV.exe is directly in it. Two "
      "folders such as GTAIV and gtaiv: keep one.\n"
      "The game didn't start: read the panel for missing files, then press PLAY once more.\n"
      "Stutter on the first play: the caches are warming up; it gets better after a few minutes.\n"
      "A crash: turn on logs in LOGS & SUPPORT, play until it happens again, then SAVE SUPPORT BUNDLE. The bundle goes to "
      "/data/JKIV/Logs, and to a USB drive if one is plugged in.\n"
      "Still wrong: SETTINGS > RE-PATCH re-applies JKIV's patches, makes a fresh Wine setup for the game if it won't start "
      "or acts strange (saves are kept), or takes JKIV's patches out of the game folder. Each one asks first.",
      NULL },
    { "ABOUT", JKIV_GTAIV,
      "SETTINGS > ABOUT shows the version, whether this copy is an official release, and the engine set and seed "
      "checksums: give these when you ask for help. The official release is at github.com/Salru13/JKIV.\n"
      "Licences and credits are in the package: licenses/ and jkiv-files/about/.\n"
      "JKIV is a fan project, not made by or affiliated with the publisher of the games. No game files are "
      "included. Only use game copies you own.",
      NULL },
};
#define HELP_N ((int)(sizeof HELP / sizeof HELP[0]))
enum { HELP_Y = 280, HELP_TREE_X = 1000, HELP_NOTE_DX = 290, HELP_INDENT = 34, HELP_BOTTOM = JK_H - 110 };

int jkiv_help_pages(void) { return HELP_N; }

/* draws (f may be NULL: measure only); returns the lowest row, *right the rightmost column */
static int help_page_draw(JkFrame *f, int p, int *right)
{
    const HelpPage *h = &HELP[p];
    int w = h->tree ? HELP_TREE_X - 60 - X0 : X1 - X0;
    int bottom = HELP_Y;
    for (const char *q = h->body; *q;) {            /* one paragraph per line, a small gap between them */
        char para[700];
        size_t n = strcspn(q, "\n");
        if (n >= sizeof para) n = sizeof para - 1;
        memcpy(para, q, n); para[n] = 0;
        q += n; if (*q == '\n') q++;
        bottom = wrap_text(f, JK_FONT_BODY, X0, bottom, w, para, JK_RGB_CHALK) + 14;
    }
    int r = X0 + w;
    if (h->tree) {
        int lh = jk_font_line_height(JK_FONT_HINT) + 6, y = HELP_Y;
        const char *t = h->tree;
        while (*t) {
            char line[160], name[96] = "", note[96] = "";
            size_t n = strcspn(t, "\n");
            if (n >= sizeof line) n = sizeof line - 1;
            memcpy(line, t, n); line[n] = 0;
            t += n; if (*t == '\n') t++;
            int depth = line[0] - '0';
            char *a = strchr(line, '|'), *b = a ? strchr(a + 1, '|') : NULL;
            if (!a || !b) continue;
            *b = 0;
            jkiv_cpy(name, sizeof name, a + 1);
            jkiv_cpy(note, sizeof note, b + 1);
            int x = HELP_TREE_X + depth * HELP_INDENT;
            if (depth && f && f->pixels) jk_fill(f, x - HELP_INDENT + 10, y + lh / 2 - 2, HELP_INDENT - 16, 3, JK_RGB_SMOKE);
            int nw = jk_text(f, JK_FONT_HINT, x, y, name, depth ? JK_RGB_CHALK : side_rgb(h->side));
            if (!f || !f->pixels) nw = jk_text_width(JK_FONT_HINT, name);
            if (x + nw > r) r = x + nw;
            if (note[0]) {
                int nx = HELP_TREE_X + HELP_NOTE_DX;
                if (nx < x + nw + 20) nx = x + nw + 20;
                jk_text(f, JK_FONT_HINT, nx, y, note, JK_RGB_SMOKE);
                int e = nx + jk_text_width(JK_FONT_HINT, note);
                if (e > r) r = e;
            }
            y += lh;
        }
        if (y > bottom) bottom = y;
    }
    if (right) *right = r;
    return bottom;
}

int jkiv_help_fit(int page, int *bottom, int *right)
{
    if (page < 0 || page >= HELP_N) return -1;
    int r = 0, b = help_page_draw(NULL, page, &r);
    if (bottom) *bottom = b;
    if (right) *right = r;
    return b <= HELP_BOTTOM && r <= X1 ? 0 : -1;
}

static void draw_help(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, "\xE2\x97\x80\xE2\x96\xB6 Page   " JK_K_CIRCLE " Back");
    int p = ((m->help_page % HELP_N) + HELP_N) % HELP_N;
    heading(f, JK_S_HELP_HEAD, HELP[p].title, HELP[p].side);
    int b = help_page_draw(NULL, p, NULL);           /* a dark plate keeps the text legible over the city */
    jk_fill_alpha(f, X0 - 30, HELP_Y - 24, X1 - X0 + 60, b - HELP_Y + 40, JK_RGB_INK, 185);
    help_page_draw(f, p, NULL);
    char pg[16];
    snprintf(pg, sizeof pg, "%d / %d", p + 1, HELP_N);
    jk_text(f, JK_FONT_BODY, X1 - jk_text_width(JK_FONT_BODY, pg), 180, pg, JK_RGB_SMOKE);
}

static void draw_repair(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, m->repair_confirm ? JK_S_REP_YESNO : "\xE2\x96\xB2\xE2\x96\xBC Choose   " JK_K_CROSS " Select   " JK_K_CIRCLE " Back");
    heading(f, JK_S_REP_HEAD, m->active == JKIV_GTAIV ? JK_S_G_IV : JK_S_G_VC, m->active);
    static const char *const L[JKIV_REP_COUNT] = { JK_S_REP_FILES, JK_S_REP_REBUILD, JK_S_REP_REMOVE };
    static const char *const H[JKIV_REP_COUNT] = { JK_S_REP_HINT_FILES, JK_S_REP_HINT_REBUILD, JK_S_REP_HINT_REMOVE };
    int fo = ((m->repair_focus % JKIV_REP_COUNT) + JKIV_REP_COUNT) % JKIV_REP_COUNT;
    for (int i = 0; i < JKIV_REP_COUNT; i++) row(f, 280 + i * 86, fo == i, side_rgb(m->active), L[i], NULL, m->siren);
    wrap_text(f, JK_FONT_BODY, X0, 660, 1500, H[fo], JK_RGB_SMOKE);
    if (m->repair_confirm) {   /* "Are you sure?" over the list */
        int bx = 360, by = 300, bw = JK_W - 720, bh = 360;
        jk_fill_alpha(f, 0, 0, JK_W, JK_H - 96, JK_RGB_INK, 150);
        jk_fill_alpha(f, bx, by, bw, bh, JK_RGB_INK, 240);
        jk_fill(f, bx, by, bw, 6, side_rgb(m->active));
        jk_text(f, JK_FONT_HEAD, bx + 50, by + 50, L[fo], JK_RGB_CHALK);
        int y = wrap_text(f, JK_FONT_BODY, bx + 50, by + 130, bw - 100, JK_S_REP_ASK, JK_RGB_CHALK);
        wrap_text(f, JK_FONT_HINT, bx + 50, y + 10, bw - 100, H[fo], JK_RGB_SMOKE);
        jk_text(f, JK_FONT_BODY, bx + 50, by + bh - 70, JK_S_REP_YESNO, JK_RGB_CHALK);
    }
}

static void draw_failed(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, JK_K_CROSS " Try again   " JK_K_TRIANGLE " Turn on logs   " JK_K_SQUARE " Save support bundle   " JK_K_CIRCLE " Home");
    heading(f, JK_S_FAILED_HEAD, NULL, 0);
    jk_text(f, JK_FONT_HEAD, X0, 280, m->failed_game == JKIV_VC ? JK_S_FAILED_VC : JK_S_FAILED_IV, JK_RGB_RED_TEXT);
    int y = wrap_text(f, JK_FONT_BODY, X0, 370, 1500, JK_S_FAILED_BODY, JK_RGB_CHALK);
    if (m->failure) wrap_text(f, JK_FONT_HINT, X0, y + 20, 1500, m->failure, JK_RGB_SMOKE);
    jk_text(f, JK_FONT_HINT, X0, JK_H - 150, "E501", JK_RGB_SMOKE);
}

static void draw_setup(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, NULL);
    char t[96];
    snprintf(t, sizeof t, JK_S_SETUP_HEAD, m->prog_what);
    heading(f, t, NULL, 0);
    wrap_text(f, JK_FONT_BODY, X0, 290, 1500, JK_S_SETUP_BODY, JK_RGB_CHALK);
    int w = 1500, done = m->prog_total > 0 ? (int)((long long)w * m->prog_done / m->prog_total) : (m->prog_done * 37) % w;
    jk_fill_alpha(f, X0, 460, w, 24, JK_RGB_ASPHALT, 230);
    jk_fill(f, X0, 460, done > w ? w : done, 24, side_rgb(m->active));
    if (m->prog_total > 0) {
        snprintf(t, sizeof t, "%d / %d", m->prog_done, m->prog_total);
        jk_text(f, JK_FONT_HINT, X0, 500, t, JK_RGB_SMOKE);
    }
}

static void draw_message(JkFrame *f, const JkivModel *m)
{
    chrome(f, m, JK_K_CROSS " OK");
    heading(f, m->msg_head, NULL, 0);
    wrap_text(f, JK_FONT_BODY, X0, 290, 1500, m->msg, m->msg_bad ? JK_RGB_RED_TEXT : JK_RGB_CHALK);
}

void jkiv_draw(JkFrame *f, const JkivModel *m)
{
    if (!f || !f->pixels || !m) return;
    switch (m->screen) {
    case JKS_HOME: draw_home(f, m); break;
    case JKS_SETTINGS: draw_settings(f, m); break;
    case JKS_LOGS: draw_logs(f, m); break;
    case JKS_FF: draw_ff(f, m); break;
    case JKS_FOLDER: draw_folder(f, m); break;
    case JKS_ABOUT: draw_about(f, m); break;
    case JKS_HELP: draw_help(f, m); break;
    case JKS_FAILED: draw_failed(f, m); break;
    case JKS_SETUP: draw_setup(f, m); break;
    case JKS_MESSAGE: draw_message(f, m); break;
    case JKS_REPAIR: draw_repair(f, m); break;
    }
}
