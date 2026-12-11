/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* Original art: neon rain night city, JKIV neon monogram, pad glyphs, traffic (spec 6). */
#include "jk_test.h"
#include "jk_art.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static JkFrame frame_new(void)
{
    JkFrame f = { calloc((size_t)JK_W * JK_H, 4), JK_W, JK_H, JK_W * 4 };
    return f;
}
static uint32_t px(const JkFrame *f, int x, int y) { return ((const uint32_t *)(const void *)f->pixels)[(size_t)y * f->width + x]; }
static int lum(uint32_t c) { return (int)(((c >> 16) & 255) * 3 + ((c >> 8) & 255) * 6 + (c & 255)) / 10; }

static void background_deterministic(void)
{
    JkFrame a = frame_new(), b = frame_new();
    jk_background(&a);
    jk_art_release();                          /* rebuilt from scratch */
    jk_background(&b);
    CHECK(memcmp(a.pixels, b.pixels, (size_t)JK_W * JK_H * 4) == 0);
    free(a.pixels); free(b.pixels);
}

/* r11 (owner): JKIV's own look, "neon rain": a night downtown, neon signs mirrored in wet asphalt.
 * Dark sky at the top, saturated neon right of the menu scrim, dark street at the bottom. */
static void neon_rain_is_the_default(void)
{
    CHECK(jk_art_style() == 1);
    JkFrame f = frame_new();
    jk_background(&f);
    CHECK(lum(px(&f, 960, 20)) < 40);
    int neon = 0, mirror = 0;
    for (int y = 200; y < 1000; y += 3)
        for (int x = 1200; x < 1880; x += 5) {
            uint32_t c = px(&f, x, y);
            int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
            int hot = (r > 150 && b > 90 && g < r - 70) || (b > 150 && g > 130 && r < g - 70);
            if (hot) { if (y < 800) neon++; else mirror++; }
        }
    CHECK(neon > 20);       /* the signs */
    CHECK(mirror > 20);     /* and their reflections on the street */
    CHECK(lum(px(&f, 960, 1070)) < 40);
    free(f.pixels);
}

/* The background never draws over a frame larger than itself: a smaller
 * frame is clipped, not overrun (ASan checks the bounds). */
static void background_small_frame(void)
{
    JkFrame f = { calloc(64 * 32, 4), 64, 32, 64 * 4 };
    jk_background(&f);
    CHECK(px(&f, 0, 0) != 0 || px(&f, 63, 31) != 0);
    free(f.pixels);
}

static void wordmark_neon_monogram(void)   /* JKIV: pale-pink "JK", ice-cyan "IV", pink|cyan tube underline */
{
    JkFrame f = frame_new();
    memset(f.pixels, 0, (size_t)JK_W * JK_H * 4);
    int w = jk_wordmark(&f, 100, 100, JK_FONT_HEAD);
    CHECK(w > 80);
    int jk = 0, iv = 0, pink = 0, cyan = 0;
    for (int y = 90; y < 200; y++)
        for (int x = 100; x < 100 + w + 20; x++) {
            uint32_t c = px(&f, x, y);
            jk += c == 0xFFD6F0; iv += c == 0xB8F6FF; pink += c == 0xFF3FA4; cyan += c == 0x2FE6FF;
        }
    CHECK(jk > 10 && iv > 10 && pink > 10 && cyan > 10);
    free(f.pixels);
}

static void glyph_shapes_differ(void)
{
    JkFrame f = frame_new();
    uint32_t sums[JK_BTN_COUNT];
    for (int b = 0; b < JK_BTN_COUNT; b++) {
        memset(f.pixels, 0, (size_t)JK_W * JK_H * 4);
        jk_button_glyph(&f, 10, 10, 44, (JkButton)b);
        uint32_t s = 0;
        for (int y = 0; y < 70; y++) for (int x = 0; x < 70; x++) s = s * 31u + px(&f, x, y);
        sums[b] = s;
        CHECK(px(&f, 32, 32) != 0 || px(&f, 20, 32) != 0);   /* something is drawn */
    }
    for (int i = 0; i < JK_BTN_COUNT; i++)
        for (int j = i + 1; j < JK_BTN_COUNT; j++) CHECK(sums[i] != sums[j]);
    free(f.pixels);
}

/* Traffic streaks loop every 3 s. */
static void streaks_loop_3s(void)
{
    JkFrame a = frame_new(), b = frame_new(), c = frame_new();
    jk_background(&a); jk_background(&b); jk_background(&c);
    jk_streaks(&a, 0);
    jk_streaks(&b, 500);
    jk_streaks(&c, 3000);
    size_t n = (size_t)JK_W * JK_H * 4;
    CHECK(memcmp(a.pixels, b.pixels, n) != 0);
    CHECK(memcmp(a.pixels, c.pixels, n) == 0);
    free(a.pixels); free(b.pixels); free(c.pixels);
}

static void status_icons_coloured(void)
{
    JkFrame f = frame_new();
    static const uint32_t want[JK_ICON_COUNT] = { JK_RGB_OK, JK_RGB_SIREN_RED, JK_RGB_DUSK, JK_RGB_SMOKE, JK_RGB_DUSK };
    for (int i = 0; i < JK_ICON_COUNT; i++) {
        memset(f.pixels, 0, (size_t)JK_W * JK_H * 4);
        jk_status_icon(&f, 10, 10, 40, (JkIcon)i);
        int hits = 0;
        for (int y = 10; y < 50; y++) for (int x = 10; x < 50; x++) hits += px(&f, x, y) == want[i];
        CHECK(hits > 8);
    }
    free(f.pixels);
}

int main(void)
{
    RUN(status_icons_coloured);
    RUN(background_deterministic);
    RUN(neon_rain_is_the_default);
    RUN(background_small_frame);
    RUN(wordmark_neon_monogram);
    RUN(glyph_shapes_differ);
    RUN(streaks_loop_3s);
    jk_art_release();
    return jk_test_report("test_art");
}
