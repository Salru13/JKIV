/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* Host helper of config_gate.py: the real launcher code presses PLAY for both games on a prepared folder.
 *   config_gate_play <jkiv-files> <product root>      0 = both games would start */
#include "jkiv_app.h"

#include <stdio.h>
#include <string.h>

static int no_present(void *c, const JkFrame *f) { (void)c; (void)f; return 0; }
static uint64_t now_ns(void *c) { static uint64_t t; (void)c; return t += 1000000; }
static void no_sleep(void *c, uint32_t us) { (void)c; (void)us; }
static void to_stderr(void *c, const char *line) { (void)c; fprintf(stderr, "  %s\n", line); }

int main(int argc, char **argv)
{
    static JkivApp a;
    static char sys[600], logs[600], app[600];
    const char *roots[1] = { app };
    if (argc != 3) return 2;
    snprintf(sys, sizeof sys, "%s/System", argv[2]);
    snprintf(logs, sizeof logs, "%s/Logs", argv[2]);
    snprintf(app, sizeof app, "%s", argv[1]);
    char *cut = strrchr(app, '/');
    if (cut) *cut = 0;
    JkivServices s = { 0 };
    s.present = no_present; s.now_ns = now_ns; s.sleep_us = no_sleep; s.log = to_stderr;
    s.product_root = argv[2]; s.system_root = sys; s.logs_dir = logs; s.files_dir = argv[1];
    s.app_roots = roots; s.napp_roots = 1; s.build_id = "config gate";
    if (jkiv_app_init(&a, &s, NULL) != 0) return 1;
    for (int g = 0; g < JKIV_NGAMES; g++) {
        char why[300] = "";
        int rc = -1;
        for (int i = 0; i < 3 && rc != 0; i++) rc = jkiv_app_prepare_play(&a, g, why, sizeof why);   /* one PLAY may stop to say which mods it set aside */
        if (rc != 0) { fprintf(stderr, "PLAY %d stops: %s %s %s\n", g, a.m.msg_head, a.m.msg, why); return 1; }
    }
    jkiv_app_free(&a);
    return 0;
}
