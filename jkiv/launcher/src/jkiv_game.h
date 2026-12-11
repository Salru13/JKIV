/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/*
 * JKIV: the two games' folders and what GTAIV.exe is (design section 6).
 * Read only; nothing here writes.
 */
#ifndef JKIV_GAME_H
#define JKIV_GAME_H

#include <stddef.h>

enum { JKIV_GTAIV = 0, JKIV_VC = 1, JKIV_NGAMES = 2 };

/* the two known 1.0.8.0 images (SizeOfImage) */
#define JKIV_SOI_IV 0x18b2000u   /* retail GTA IV 1.0.8.0 */
#define JKIV_SOI_VC 0x18c8000u   /* the 1.0.8.0 exe that VCANGE ships */

typedef enum JkivExeState { JKIV_EXE_NONE = 0, JKIV_EXE_BAD, JKIV_EXE_OK } JkivExeState;

typedef struct JkivExe {
    JkivExeState state;
    unsigned soi;              /* PE SizeOfImage */
    unsigned v[4];             /* FileVersion a.b.c.d (0 when the exe has none) */
    int has_version;
    int recommended;           /* 1.0.8.0 on a known image: the extra patches */
    const char *variant;       /* "iv" / "vc": the vcfast image variant, NULL: none */
    int complete_edition;      /* FileVersion 1.2.x */
    char sha[65];
    char label[64];            /* "1.0.8.0", "Complete Edition 1.2.0.59", "1.0.7.0" ... */
} JkivExe;

/* Reads <game_dir>/GTAIV.exe (any letter case of the file name). 0: out filled
 * (state NONE when there is no exe), <0 bad arguments. */
int jkiv_exe_inspect(const char *game_dir, JkivExe *out);
/* The same on an exe already in memory (tests). */
void jkiv_exe_parse(const unsigned char *data, size_t len, JkivExe *out);

/* The game folder <root>/<leaf> in any letter case.
 *  1 found (out), 0 none (out = <root>/<leaf>), -1 two spellings (out = first, other = second). */
int jkiv_find_dir(const char *root, const char *leaf, char *out, size_t cap, char *other, size_t ocap);

/* Vice City requirements (design 6.3): bit set = missing. */
enum { JKIV_REQ_FOLDER = 1, JKIV_REQ_EXE = 2, JKIV_REQ_LOADER = 4, JKIV_REQ_UPDATE = 8 };
int jkiv_vc_requirements(const char *game_dir, const JkivExe *exe);

/* Unix path -> "Z:\..." Windows path. 0 ok. */
int jkiv_win_path(const char *unix_path, char *out, size_t cap);

#endif
