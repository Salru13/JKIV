/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* JKIV's own art. See jk_art.h. Integer hash noise and plain arithmetic
 * only (no sin/cos/pow), so every host draws the same pixels. */
#include "jk_art.h"

#include <stdlib.h>
#include <string.h>

static uint32_t *g_bg;
static int g_style = 1;   /* 1 neon rain (JKIV r11 default); 2 sunset coast (alternative); 0 the first harbour dusk */

/* ------------------------------------------------------------------ */
/* Helpers                                                            */
/* ------------------------------------------------------------------ */

static uint32_t hash32(uint32_t x)
{
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
static uint32_t hash2(int x, int y, uint32_t seed) { return hash32((uint32_t)x * 0x9E3779B1u ^ hash32((uint32_t)y + seed)); }

static inline int ch(uint32_t c, int s) { return (int)((c >> s) & 255); }
static inline uint32_t rgb3(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
static inline uint32_t mixc(uint32_t d, uint32_t s, int a)
{
    if (a <= 0) return d;
    if (a >= 255) return s;
    return rgb3((ch(d, 16) * (255 - a) + ch(s, 16) * a + 127) / 255, (ch(d, 8) * (255 - a) + ch(s, 8) * a + 127) / 255,
                (ch(d, 0) * (255 - a) + ch(s, 0) * a + 127) / 255);
}
static inline uint32_t addc(uint32_t d, uint32_t s, int a)
{
    if (a <= 0) return d;
    return rgb3(ch(d, 16) + (ch(s, 16) * a + 127) / 255, ch(d, 8) + (ch(s, 8) * a + 127) / 255, ch(d, 0) + (ch(s, 0) * a + 127) / 255);
}

/* A buffer view used for both the cache and frames. */
typedef struct Canvas { uint32_t *p; int w, h, stride; } Canvas;
static inline uint32_t *at(Canvas *c, int x, int y) { return c->p + (size_t)y * (size_t)c->stride + (size_t)x; }

static void cv_glow(Canvas *c, int cx, int cy, int rx, int ry, uint32_t rgb, int alpha)
{
    if (rx <= 0 || ry <= 0 || alpha <= 0) return;
    int y0 = cy - ry < 0 ? 0 : cy - ry, y1 = cy + ry >= c->h ? c->h - 1 : cy + ry;
    int x0 = cx - rx < 0 ? 0 : cx - rx, x1 = cx + rx >= c->w ? c->w - 1 : cx + rx;
    float irx = 1.0f / ((float)rx * (float)rx), iry = 1.0f / ((float)ry * (float)ry);
    for (int y = y0; y <= y1; y++) {
        float dy = (float)(y - cy);
        float fy = dy * dy * iry;
        for (int x = x0; x <= x1; x++) {
            float dx = (float)(x - cx);
            float d = dx * dx * irx + fy;
            if (d >= 1.0f) continue;
            float k = (1.0f - d) * (1.0f - d);
            uint32_t *p = at(c, x, y);
            *p = addc(*p, rgb, (int)(k * (float)alpha + 0.5f));
        }
    }
}

static void cv_rect(Canvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w, y1 = y + h > c->h ? c->h : y + h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) { uint32_t *p = at(c, xx, yy); *p = mixc(*p, rgb, alpha); }
}

static void cv_rect_add(Canvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w, y1 = y + h > c->h ? c->h : y + h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) { uint32_t *p = at(c, xx, yy); *p = addc(*p, rgb, alpha); }
}

/* A light streak from x (tail) to x + len (head), additive, brightest at the
 * head when dir > 0 (else at x). 3 px tall with a soft 1 px fringe. */
static void cv_streak(Canvas *c, int x, int y, int len, int dir, uint32_t rgb, int alpha)
{
    for (int i = 0; i < len; i++) {
        int t = dir > 0 ? i : len - 1 - i;        /* 0 at the tail */
        int a = alpha * (t + 1) * (t + 1) / (len * len);
        int xx = x + i;
        if (xx < 0 || xx >= c->w) continue;
        for (int k = -2; k <= 2; k++) {
            int yy = y + k;
            if (yy < 0 || yy >= c->h) continue;
            int ak = k == 0 ? a : (k == -1 || k == 1) ? a * 2 / 3 : a / 5;
            uint32_t *p = at(c, xx, yy);
            *p = addc(*p, rgb, ak);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Background                                                         */
/* ------------------------------------------------------------------ */

#define HORIZON 640
#define DECK_Y 760

typedef struct Stop { int y; uint32_t c; } Stop;
static const Stop SKY[] = {
    { 0, 0x070A16 }, { 240, 0x141530 }, { 420, 0x3A1C3E }, { 560, 0x8A3A34 }, { 620, 0xD06A34 }, { HORIZON, 0xE88A42 },
};

static uint32_t sky_at(int y)
{
    const int n = (int)(sizeof SKY / sizeof SKY[0]);
    if (y <= SKY[0].y) return SKY[0].c;
    for (int i = 1; i < n; i++)
        if (y <= SKY[i].y) {
            int t = (y - SKY[i - 1].y) * 255 / (SKY[i].y - SKY[i - 1].y);
            return mixc(SKY[i - 1].c, SKY[i].c, t);
        }
    return SKY[n - 1].c;
}

/* One layer of building silhouettes standing on base_y. */
static void skyline(Canvas *c, uint32_t seed, int x_from, int base_y, int min_h, int max_h, int min_w, int max_w,
                    uint32_t col, int windows, int win_alpha)
{
    int x = x_from - (int)(hash32(seed) % 60);
    int i = 0;
    while (x < c->w) {
        uint32_t r = hash32(seed + (uint32_t)i * 7919u);
        int w = min_w + (int)(r % (uint32_t)(max_w - min_w + 1));
        int h = min_h + (int)((r >> 8) % (uint32_t)(max_h - min_h + 1));
        /* a few towers stand out */
        if (((r >> 20) & 15) == 0) h = h * 3 / 2;
        int top = base_y - h;
        cv_rect(c, x, top, w, h, col, 255);
        /* a stepped roof or antenna on some */
        if (((r >> 24) & 3) == 0) cv_rect(c, x + w / 4, top - h / 10, w / 2, h / 10, col, 255);
        if (((r >> 26) & 7) == 1) {
            cv_rect(c, x + w / 2 - 1, top - h / 4, 3, h / 4, col, 255);
            cv_glow(c, x + w / 2, top - h / 4, 7, 7, JK_RGB_SIREN_RED, 160);
        }
        if (windows) {
            for (int wy = top + 10; wy < base_y - 8; wy += 14)
                for (int wx = x + 6; wx < x + w - 8; wx += 11) {
                    uint32_t q = hash2(wx, wy, seed);
                    if ((q & 255) >= (uint32_t)windows) continue;
                    uint32_t wc = (q >> 8) % 5 == 0 ? 0x9CC4FF : (q >> 8) % 5 == 1 ? 0xFFE2B0 : 0xFFB866;
                    cv_rect(c, wx, wy, 4, 6, wc, win_alpha * (int)(128 + ((q >> 16) & 127)) / 255);
                }
        }
        x += w + (int)((r >> 12) % 6);
        i++;
    }
}

static void finish_bg(Canvas *c);

static void build_background(Canvas *c)
{
    /* sky */
    for (int y = 0; y < c->h; y++) {
        uint32_t s = sky_at(y);
        for (int x = 0; x < c->w; x++) *at(c, x, y) = s;
    }
    /* low sun behind the city, and the two police glows on the horizon */
    cv_glow(c, 1320, HORIZON + 10, 760, 240, 0xFF8A3A, 110);
    cv_glow(c, 1320, HORIZON, 260, 70, 0xFFD08A, 90);
    cv_glow(c, 300, HORIZON - 30, 340, 140, JK_RGB_SIREN_RED, 100);
    cv_glow(c, 1680, HORIZON - 30, 360, 140, JK_RGB_SIREN_BLUE, 120);

    /* city: far haze, middle, near */
    skyline(c, 11u, 0, HORIZON + 30, 30, 120, 28, 80, 0x3B2440, 0, 0);
    cv_rect(c, 0, HORIZON + 10, c->w, 30, 0x5A3040, 90);              /* haze over the far city */
    skyline(c, 23u, 0, DECK_Y + 4, 60, 230, 40, 110, 0x161423, 30, 200);
    /* near towers framing the right side */
    skyline(c, 37u, 1460, DECK_Y + 4, 300, 430, 110, 190, 0x0A0B11, 18, 160);
    /* ground behind the deck */
    for (int y = DECK_Y; y < c->h; y++) {
        int t = (y - DECK_Y) * 255 / (c->h - DECK_Y);
        uint32_t g = mixc(0x12111A, 0x050608, t);
        for (int x = 0; x < c->w; x++) *at(c, x, y) = g;
    }

    /* the elevated highway: deck, rail highlight, pillars */
    cv_rect(c, 0, DECK_Y, c->w, 46, 0x0E0F16, 255);
    cv_rect(c, 0, DECK_Y - 4, c->w, 4, 0x2A2230, 255);
    cv_rect_add(c, 0, DECK_Y - 4, c->w, 1, 0xFF9A3C, 70);
    for (int x = 40; x < c->w; x += 260) cv_rect(c, x, DECK_Y + 46, 34, c->h, 0x0B0C12, 255);
    /* street lamps along the rail */
    for (int x = 90; x < c->w; x += 180) cv_glow(c, x, DECK_Y - 18, 22, 12, 0xFFB060, 120);
    /* static traffic: tail lights going right, headlights coming left */
    for (int i = 0; i < 9; i++) {
        uint32_t r = hash32(101u + (uint32_t)i);
        int x = (int)(r % (uint32_t)c->w);
        cv_streak(c, x, DECK_Y + 14, 120 + (int)((r >> 10) % 160), 1, JK_RGB_SIREN_RED, 150);
        uint32_t q = hash32(211u + (uint32_t)i);
        int x2 = (int)(q % (uint32_t)c->w);
        cv_streak(c, x2, DECK_Y + 30, 120 + (int)((q >> 10) % 160), -1, 0xFFE6C0, 120);
    }

    /* harbour water under the deck: broken reflections of the dusk and the lights */
    for (int y = DECK_Y + 70; y < c->h - 40; y += 5) {
        int fade = 150 - (y - DECK_Y - 70) * 140 / (c->h - DECK_Y - 110);
        for (int k = 0; k < 26; k++) {
            uint32_t q = hash2(k, y, 0x5EA5u);
            int x = (int)(q % (uint32_t)c->w), len = 12 + (int)((q >> 12) % 90u);
            uint32_t col = (q >> 8) % 7 == 0 ? JK_RGB_SIREN_BLUE : (q >> 8) % 7 == 1 ? JK_RGB_SIREN_RED : 0xE88A42;
            cv_rect_add(c, x, y, len, 2, col, fade * (int)(40 + ((q >> 20) & 63)) / 255);
        }
    }

    finish_bg(c);
}

/* left scrim, vignette and grain: shared by every style */
static void finish_bg(Canvas *c)
{
    /* left scrim: menus and panels sit on the left, keep them legible */
    for (int x = 0; x < c->w && x < 1200; x++) {
        int a = 170 * (1200 - x) / 1200;
        for (int y = 0; y < c->h; y++) { uint32_t *p = at(c, x, y); *p = mixc(*p, 0x05060A, a); }
    }
    /* vignette and grain (the grit) */
    for (int y = 0; y < c->h; y++) {
        int dy = y - c->h / 2;
        long long fy = (long long)dy * dy * 1000 / ((long long)(c->h / 2) * (c->h / 2));
        for (int x = 0; x < c->w; x++) {
            int dx = x - c->w / 2;
            long long d = (long long)dx * dx * 1000 / ((long long)(c->w / 2) * (c->w / 2)) + fy;   /* 0..2000 */
            uint32_t *p = at(c, x, y);
            if (d > 450) { int a = (int)((d - 450) * 200 / 1550); *p = mixc(*p, 0x000000, a > 200 ? 200 : a); }
            int n = (int)(hash2(x, y, 0xC0FFEEu) % 9u) - 4;
            *p = rgb3(ch(*p, 16) + n, ch(*p, 8) + n, ch(*p, 0) + n);
        }
    }
}


/* ------------------------------------------------------------------ */
/* JKIV's own look (r11, owner): neon rain; sunset coast alternative   */
/* ------------------------------------------------------------------ */

static void sky_grad(Canvas *c, const Stop *st, int n, int y_to)
{
    for (int y = 0; y < y_to && y < c->h; y++) {
        uint32_t s = st[n - 1].c;
        if (y <= st[0].y) s = st[0].c;
        else
            for (int i = 1; i < n; i++)
                if (y <= st[i].y) { s = mixc(st[i - 1].c, st[i].c, (y - st[i - 1].y) * 255 / (st[i].y - st[i - 1].y)); break; }
        for (int x = 0; x < c->w; x++) *at(c, x, y) = s;
    }
}

static void ground_grad(Canvas *c, int y0, uint32_t top, uint32_t bottom)
{
    for (int y = y0 < 0 ? 0 : y0; y < c->h; y++) {
        uint32_t g = mixc(top, bottom, (y - y0) * 255 / (c->h - y0));
        for (int x = 0; x < c->w; x++) *at(c, x, y) = g;
    }
}

/* a round-ish dab of radius r (for thick curves) */
static void cv_dab(Canvas *c, int cx, int cy, int r, uint32_t rgb)
{
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r && cx + x >= 0 && cx + x < c->w && cy + y >= 0 && cy + y < c->h) *at(c, cx + x, cy + y) = rgb;
}

/* quadratic curve a -> b with control q, thickness from r0 to r1 */
static void cv_curve(Canvas *c, int ax, int ay, int qx, int qy, int bx, int by, int r0, int r1, uint32_t rgb)
{
    for (int i = 0; i <= 200; i++) {
        float t = (float)i / 200.0f, u = 1.0f - t;
        float x = u * u * (float)ax + 2 * u * t * (float)qx + t * t * (float)bx;
        float y = u * u * (float)ay + 2 * u * t * (float)qy + t * t * (float)by;
        cv_dab(c, (int)x, (int)y, r0 + (int)((float)(r1 - r0) * t + 0.5f), rgb);
    }
}

/* 1: NEON RAIN - a night downtown after rain: neon signs, wet asphalt mirrors, rain */
#define NR_GROUND 800
static void build_neon_rain(Canvas *c)
{
    static const Stop S[] = { { 0, 0x04050C }, { 380, 0x0B1024 }, { 640, 0x1E1A40 }, { NR_GROUND, 0x3A2450 } };
    sky_grad(c, S, 4, NR_GROUND);
    cv_glow(c, 1300, NR_GROUND - 40, 900, 260, 0x6A2A8A, 90);     /* city glow in the low clouds */
    skyline(c, 51u, 0, NR_GROUND - 20, 120, 360, 40, 90, 0x221E3E, 22, 90);
    skyline(c, 63u, 0, NR_GROUND, 200, 520, 70, 150, 0x0B0C17, 14, 150);
    /* neon signs on the near towers: vertical blades and horizontal bars */
    static const uint32_t NEON[] = { 0xFF3FA4, 0x2FE6FF, 0xFFB23F, 0x9B5CFF, 0x3FFF9A };
    int sx[16], sw[16], sb[16]; uint32_t sc[16]; int ns = 0;
    for (int i = 0; i < 14; i++) {
        uint32_t r = hash32(901u + (uint32_t)i * 31u);
        int x = 700 + (int)(r % 1180u), vertical = (r >> 9) & 1;
        int w = vertical ? 14 + (int)((r >> 12) % 10u) : 60 + (int)((r >> 12) % 90u);
        int h = vertical ? 80 + (int)((r >> 16) % 140u) : 14 + (int)((r >> 16) % 8u);
        int y = NR_GROUND - 120 - (int)((r >> 20) % 300u) - h;
        uint32_t col = NEON[(r >> 26) % 5u];
        cv_glow(c, x + w / 2, y + h / 2, w + 40, h + 40, col, 70);
        cv_rect(c, x, y, w, h, col, 255);
        cv_rect(c, x + w / 2 - (vertical ? 2 : w / 2 - 4), y + h / 2 - (vertical ? h / 2 - 4 : 2), vertical ? 4 : w - 8, vertical ? h - 8 : 4,
                mixc(col, 0xFFFFFF, 170), 255);   /* the hot tube core */
        if (ns < 16) { sx[ns] = x; sw[ns] = w; sb[ns] = y + h; sc[ns] = col; ns++; }
    }
    /* street lamps (sodium) */
    for (int x = 760; x < c->w; x += 300) { cv_rect(c, x, NR_GROUND - 150, 4, 150, 0x07070C, 255); cv_glow(c, x + 2, NR_GROUND - 150, 40, 26, 0xFFB45A, 140); }
    /* wet asphalt */
    ground_grad(c, NR_GROUND, 0x0D0C18, 0x040408);
    /* mirror of the neon on the wet street: rippled vertical smears that widen and fade with distance,
     * broken by dry patches, plus short bright glints near the kerb */
    for (int i = 0; i < ns; i++) {
        int lift = (NR_GROUND - sb[i]) / 5;
        for (int y = NR_GROUND + 3 + lift; y < c->h; y++) {
            int d = y - NR_GROUND;
            int a = 190 - d * 190 / 240;
            if (a <= 0) break;
            uint32_t q = hash2(i, y >> 1, 0xA5u);
            if ((q >> 8) % 9u == 0) continue;                            /* a dry patch */
            int ripple = (int)((hash2(y >> 2, i, 0x77u) % 7u)) - 3;
            int widen = d / 14;
            cv_rect_add(c, sx[i] - widen / 2 + ripple, y, sw[i] + widen, 1, sc[i], a * (int)(150 + (q & 105)) / 255);
            if ((q & 31) == 0) cv_rect_add(c, sx[i] - 20 + ripple * 4, y, sw[i] + 40, 1, mixc(sc[i], 0xFFFFFF, 120), a / 2);
        }
    }
    /* lamp pools on the asphalt */
    for (int x = 760; x < c->w; x += 300) cv_glow(c, x + 2, NR_GROUND + 60, 70, 50, 0xFFB45A, 50);
    /* lane line and the curb highlight */
    cv_rect_add(c, 0, NR_GROUND, c->w, 2, 0xFFB45A, 60);
    for (int x = 0; x < c->w; x += 160) cv_rect_add(c, x, 960, 90, 6, 0xD8D8E0, 40);
    /* rain: thin slanted lines */
    for (int i = 0; i < 900; i++) {
        uint32_t q = hash32(7001u + (uint32_t)i);
        int x = (int)(q % (uint32_t)c->w), y = (int)((q >> 11) % (uint32_t)c->h), len = 18 + (int)((q >> 22) % 30u);
        for (int k = 0; k < len; k++) {
            int xx = x - k / 4, yy = y + k;
            if (xx < 0 || yy >= c->h) break;
            uint32_t *p = at(c, xx, yy);
            *p = addc(*p, 0x9DB4D8, 26);
        }
    }
    finish_bg(c);
}

/* 2: SUNSET COAST - a striped low sun over the sea, a hotel strip, palm silhouettes */
#define SC_SEA 640
static void build_sunset_coast(Canvas *c)
{
    static const Stop S[] = { { 0, 0x0B1F33 }, { 220, 0x2C2E5E }, { 420, 0x8A3E72 }, { 560, 0xE0656A }, { SC_SEA, 0xF8A55C } };
    sky_grad(c, S, 5, SC_SEA);
    /* the sun: disc with horizontal cut bands growing toward the sea */
    const int cx = 1340, cy = 520, r = 230;
    for (int y = cy - r; y < SC_SEA; y++) {
        int dy = y - cy;
        if (y < 0) continue;
        int band = y > cy - 40 && ((y - (cy - 40)) % 28) < 4 + (y - (cy - 40)) / 22;
        if (band) continue;
        int t = (y - (cy - r)) * 255 / (2 * r);
        uint32_t col = mixc(0xFFE67A, 0xFF5A7A, t);
        for (int x = cx - r; x <= cx + r; x++) {
            int dx = x - cx;
            if (dx * dx + dy * dy > r * r || x < 0 || x >= c->w) continue;
            *at(c, x, y) = col;
        }
    }
    cv_glow(c, cx, cy, 620, 300, 0xFF8A5A, 70);
    /* hotel strip on the far shore (left) */
    skyline(c, 77u, 0, SC_SEA, 30, 110, 50, 120, 0x3A2450, 60, 120);
    /* the sea */
    for (int y = SC_SEA; y < 820; y++) {
        uint32_t g = mixc(0x3A3A70, 0x0E1430, (y - SC_SEA) * 255 / (820 - SC_SEA));
        for (int x = 0; x < c->w; x++) *at(c, x, y) = g;
    }
    for (int y = SC_SEA + 2; y < 820; y += 4) {   /* sun glitter path */
        int spread = 60 + (y - SC_SEA) * 2;
        for (int k = 0; k < 10; k++) {
            uint32_t q = hash2(k, y, 0x5u);
            int x = cx - spread + (int)(q % (uint32_t)(2 * spread)), len = 10 + (int)((q >> 12) % 60u);
            cv_rect_add(c, x, y, len, 2, (q >> 8) & 1 ? 0xFFD27A : 0xFF7A8A, 90 - (y - SC_SEA) / 3);
        }
    }
    /* coast road and beach */
    ground_grad(c, 820, 0x1C1226, 0x07050C);
    cv_rect(c, 0, 820, c->w, 10, 0x2A1A30, 255);
    cv_rect_add(c, 0, 820, c->w, 2, 0xFFB06A, 80);
    for (int x = 30; x < c->w; x += 220) cv_glow(c, x, 806, 26, 14, 0xFFC27A, 110);
    /* palms (silhouettes) on the right: curved trunks, fronds as tapered arcs */
    static const int P[][4] = { { 1560, 1080, 1500, 300 }, { 1760, 1080, 1800, 240 }, { 1900, 1080, 1950, 380 } };
    for (size_t i = 0; i < sizeof P / sizeof P[0]; i++) {
        int bx = P[i][0], by = P[i][1], tx = P[i][2], ty = P[i][3];
        cv_curve(c, bx, by, bx + (tx - bx) * 2 / 3 + 40, (by + ty) / 2, tx, ty, 16, 8, 0x06050A);
        static const int F[][2] = { { -230, 40 }, { -170, 120 }, { -60, 150 }, { 80, 140 }, { 190, 100 }, { 240, 20 }, { -110, -60 }, { 120, -50 } };
        for (size_t k = 0; k < sizeof F / sizeof F[0]; k++)
            cv_curve(c, tx, ty, tx + F[k][0] / 2, ty - 70 + F[k][1] / 3, tx + F[k][0], ty + F[k][1], 7, 1, 0x06050A);
    }
    finish_bg(c);
}

void jk_art_set_style(int style)
{
    if (style < 0 || style > 2) style = 1;
    if (style != g_style) { jk_art_release(); g_style = style; }
}
int jk_art_style(void) { return g_style; }

void jk_background(JkFrame *f)
{
    if (!f || !f->pixels) return;
    if (!g_bg) {
        g_bg = malloc((size_t)JK_W * JK_H * 4);
        if (!g_bg) { /* out of memory: a plain dark frame */
            for (uint32_t y = 0; y < f->height; y++)
                for (uint32_t x = 0; x < f->width; x++) ((uint32_t *)(void *)(f->pixels + (size_t)y * f->stride))[x] = JK_RGB_INK;
            return;
        }
        Canvas c = { g_bg, JK_W, JK_H, JK_W };
        if (g_style == 1) build_neon_rain(&c);
        else if (g_style == 2) build_sunset_coast(&c);
        else build_background(&c);
    }
    uint32_t w = f->width < JK_W ? f->width : JK_W, h = f->height < JK_H ? f->height : JK_H;
    for (uint32_t y = 0; y < h; y++) memcpy(f->pixels + (size_t)y * f->stride, g_bg + (size_t)y * JK_W, (size_t)w * 4);
}

void jk_art_release(void) { free(g_bg); g_bg = NULL; }
size_t jk_art_cache_bytes(void) { return g_bg ? (size_t)JK_W * JK_H * 4 : 0; }

/* ------------------------------------------------------------------ */
/* Frame helpers                                                      */
/* ------------------------------------------------------------------ */

static int frame_canvas(JkFrame *f, Canvas *c)
{
    if (!f || !f->pixels) return 0;
    c->p = (uint32_t *)(void *)f->pixels; c->w = (int)f->width; c->h = (int)f->height; c->stride = (int)(f->stride / 4);
    return 1;
}

void jk_glow(JkFrame *f, int cx, int cy, int rx, int ry, uint32_t rgb, int alpha)
{
    Canvas c;
    if (frame_canvas(f, &c)) cv_glow(&c, cx, cy, rx, ry, rgb, alpha);
}

void jk_siren_bar(JkFrame *f, int x, int y, int w, int h, int phase)
{
    if (phase < 0) phase = 0;
    if (phase > 256) phase = 256;
    int a = phase > 255 ? 255 : phase;
    uint32_t left = mixc(JK_RGB_SIREN_RED, JK_RGB_SIREN_BLUE, a), right = mixc(JK_RGB_SIREN_BLUE, JK_RGB_SIREN_RED, a);
    int half = w / 2;
    jk_plate(f, x, y, half - 2, h, left, 255);
    jk_plate(f, x + half + 2, y, w - half - 2, h, right, 255);
}

int jk_wordmark(JkFrame *f, int x, int y, JkFont font)
{
    if (g_style == 1 || g_style == 2) {
        int line = jk_font_line_height(font), asc = jk_font_ascent(font);
        int bar = line / 16 < 4 ? 4 : line / 16, by = y + asc + line / 10, w;
        if (g_style == 1) {          /* neon tube: glow, pale core, two-colour underline */
            w = jk_text_width(font, "JKIV");
            jk_glow(f, x + w / 2, y + asc / 2, w / 2 + line / 2, asc, 0xFF3FA4, 80);
            int k = jk_text(f, font, x, y, "JK", 0xFFD6F0);
            jk_text(f, font, x + k, y, "IV", 0xB8F6FF);
            jk_plate(f, x, by, w * 2 / 3, bar / 2 + 1, 0xFF3FA4, 255);
            jk_plate(f, x + w * 2 / 3 + 6, by, w / 3 - 6, bar / 2 + 1, 0x2FE6FF, 255);
        } else {                     /* sunset: warm white JK, coral IV, three sun stripes */
            int k = jk_text(f, font, x, y, "JK", 0xFFF1DE);
            w = k + jk_text(f, font, x + k, y, "IV", 0xFF7A59);
            static const uint32_t ST[] = { 0xFFD45A, 0xFF8A4A, 0xFF4F7A };
            for (int i = 0; i < 3; i++) jk_plate(f, x, by + i * (bar / 2 + 3), w, bar / 2 + 1, ST[i], 255);
        }
        return w;
    }
    int w = jk_text(f, font, x, y, "JK", JK_RGB_CHALK);
    w += jk_text(f, font, x + w, y, "I", JK_RGB_STEEL);
    w += jk_text(f, font, x + w, y, "V", JK_RGB_NEON);
    int line = jk_font_line_height(font), asc = jk_font_ascent(font);
    int bar_h = line / 16 < 4 ? 4 : line / 16;
    int by = y + asc + line / 10;
    (void)line;
    jk_siren_bar(f, x, by, w, bar_h, 0);
    return w;
}

/* ------------------------------------------------------------------ */
/* Pad glyphs: a supersampled (4x4) shape test per pixel              */
/* ------------------------------------------------------------------ */

typedef struct Shape { JkButton b; float s; } Shape;   /* coordinates are in [0, s) */

static float seg_d2(float px, float py, float ax, float ay, float bx, float by)
{
    float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    float l2 = vx * vx + vy * vy, t = l2 > 0.0f ? (wx * vx + wy * vy) / l2 : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    float dx = wx - t * vx, dy = wy - t * vy;
    return dx * dx + dy * dy;
}

static int in_tri(float px, float py, float ax, float ay, float bx, float by, float cx, float cy)
{
    float d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
    float d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
    float d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
    int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

/* 1: inside the symbol (ink), 0: not. Coordinates relative to the centre,
 * scaled so the cap radius is 1. */
static int symbol_at(JkButton b, float x, float y)
{
    const float t = 0.10f;                         /* stroke half-width */
    switch (b) {
    case JK_BTN_CROSS:
        return seg_d2(x, y, -0.42f, -0.42f, 0.42f, 0.42f) < t * t || seg_d2(x, y, -0.42f, 0.42f, 0.42f, -0.42f) < t * t;
    case JK_BTN_CIRCLE: {
        float d = x * x + y * y;
        return d < 0.52f * 0.52f && d > 0.32f * 0.32f;
    }
    case JK_BTN_SQUARE: {
        float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        float m = ax > ay ? ax : ay;
        return m < 0.44f && m > 0.44f - 2 * t;
    }
    case JK_BTN_TRIANGLE:
        return in_tri(x, y, 0.0f, -0.50f, -0.52f, 0.40f, 0.52f, 0.40f) && !in_tri(x, y, 0.0f, -0.24f, -0.29f, 0.27f, 0.29f, 0.27f);
    case JK_BTN_UPDOWN:
        return in_tri(x, y, 0.0f, -0.62f, -0.36f, -0.10f, 0.36f, -0.10f) || in_tri(x, y, 0.0f, 0.62f, -0.36f, 0.10f, 0.36f, 0.10f);
    case JK_BTN_LEFTRIGHT:
        return in_tri(x, y, -0.62f, 0.0f, -0.10f, -0.36f, -0.10f, 0.36f) || in_tri(x, y, 0.62f, 0.0f, 0.10f, -0.36f, 0.10f, 0.36f);
    default:
        return 0;
    }
}

void jk_button_glyph(JkFrame *f, int x, int y, int size, JkButton b)
{
    if (!f || !f->pixels || size <= 4) return;
    float r = (float)size / 2.0f;
    for (int py = 0; py < size; py++)
        for (int px = 0; px < size; px++) {
            int cap = 0, ink = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    float fx = ((float)px + ((float)sx + 0.5f) / 4.0f - r) / r;
                    float fy = ((float)py + ((float)sy + 0.5f) / 4.0f - r) / r;
                    if (fx * fx + fy * fy < 1.0f) {
                        cap++;
                        if (symbol_at(b, fx, fy)) ink++;
                    }
                }
            if (!cap) continue;
            jk_put(f, x + px, y + py, JK_RGB_CHALK, cap * 255 / 16);
            if (ink) jk_put(f, x + px, y + py, JK_RGB_INK, ink * 255 / 16);
        }
}

static int icon_at(JkIcon icon, float x, float y)
{
    const float t = 0.17f;
    float d = x * x + y * y;
    switch (icon) {
    case JK_ICON_OK:
        return seg_d2(x, y, -0.62f, 0.02f, -0.18f, 0.48f) < t * t || seg_d2(x, y, -0.18f, 0.48f, 0.66f, -0.50f) < t * t;
    case JK_ICON_BAD:
        return seg_d2(x, y, -0.52f, -0.52f, 0.52f, 0.52f) < t * t || seg_d2(x, y, -0.52f, 0.52f, 0.52f, -0.52f) < t * t;
    case JK_ICON_TODO: {
        float sx = x + y * JK_SLANT;               /* slanted like the plates */
        return sx > -0.45f && sx < 0.45f && y > -0.45f && y < 0.45f;
    }
    case JK_ICON_PENDING:
        return d < 0.50f * 0.50f && d > 0.30f * 0.30f;
    case JK_ICON_ACTIVE:
        return (d < 0.70f * 0.70f && d > 0.52f * 0.52f) || d < 0.28f * 0.28f;
    default:
        return 0;
    }
}

void jk_status_icon(JkFrame *f, int x, int y, int size, JkIcon icon)
{
    static const uint32_t colour[JK_ICON_COUNT] = { JK_RGB_OK, JK_RGB_SIREN_RED, JK_RGB_DUSK, JK_RGB_SMOKE, JK_RGB_DUSK };
    if (!f || !f->pixels || size <= 4 || (int)icon < 0 || icon >= JK_ICON_COUNT) return;
    float r = (float)size / 2.0f;
    for (int py = 0; py < size; py++)
        for (int px = 0; px < size; px++) {
            int ink = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    float fx = ((float)px + ((float)sx + 0.5f) / 4.0f - r) / r;
                    float fy = ((float)py + ((float)sy + 0.5f) / 4.0f - r) / r;
                    ink += icon_at(icon, fx, fy);
                }
            if (ink) jk_put(f, x + px, y + py, colour[icon], ink * 255 / 16);
        }
}

/* ------------------------------------------------------------------ */
/* Loader traffic                                                     */
/* ------------------------------------------------------------------ */

void jk_streaks(JkFrame *f, uint64_t t_ms)
{
    Canvas c;
    if (!frame_canvas(f, &c)) return;
    const int span = JK_W + 600;                       /* a car travels this far per loop */
    const int road = g_style == 1 ? NR_GROUND + 40 : g_style == 2 ? 830 : DECK_Y;   /* the street of the style */
    int ph = (int)(t_ms % 3000u);
    for (int i = 0; i < 6; i++) {
        uint32_t r = hash32(401u + (uint32_t)i);
        int len = 180 + (int)(r % 220u);
        int laps = 1 + (int)((r >> 9) & 1u);           /* 1 or 2 laps per 3 s: the loop is exact */
        int start = (int)((r >> 12) % (uint32_t)span);
        int pos = (start + (int)((long long)ph * span * laps / 3000)) % span - 300;
        if (i & 1)
            cv_streak(&c, JK_W - pos - len, road + 30, len, -1, 0xFFF0D0, 200);
        else
            cv_streak(&c, pos, road + 14, len, 1, JK_RGB_SIREN_RED, 230);
    }
}
