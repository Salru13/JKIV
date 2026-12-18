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
    int complete_edition;      /* FileVersion 1.2.x, or the CE file size, or a 1.1+ exe without the xlive.dll import (r17: refused) */
    int imports_xlive;         /* r17: the import table names xlive.dll (1.0.x with Games for Windows Live) */
    unsigned ual_imports;      /* r17: bit i = the exe imports jkiv_ual_names[i] (an ASI loader there would load) */
    long long size;            /* the file size in bytes */
    char sha[65];
    char label[64];            /* "1.0.8.0", "Complete Edition 1.2.0.59", "1.0.7.0" ... */
} JkivExe;

/* the Complete Edition GTAIV.exe (1.2.0.x, no Games for Windows Live): 17,422,976 bytes */
#define JKIV_CE_SIZE 17422976LL
/* the file names Ultimate ASI Loader works under (a proxy DLL the exe loads); NULL-terminated. xlive.dll first. */
extern const char *const jkiv_ual_names[];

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

/* r17: an ASI loader is in the folder: xlive.dll or dinput8.dll, or another Ultimate ASI Loader proxy name that
 * this exe imports (any letter case). 1 yes, 0 no. */
int jkiv_asi_loader_present(const char *game_dir, const JkivExe *exe);
/* r17: plugins known to crash on PS4 in the game folder, plugins/ and scripts/ (discord_rpc.asi, ScriptHook.dll,
 * ScriptHookHook.dll, ZMenuIV.asi, ScriptHookDotNet*, *.net.dll). Read only. Returns how many; list = "plugins/x.asi, ...".
 * moved (may be NULL): 1 = that file is set aside at PLAY anyway (where: 0 the folder, 1 plugins/, 2 scripts/), not listed. */
int jkiv_plugin_check(const char *game_dir, char *list, size_t cap, int (*moved)(int where, const char *name));
/* r17: another Ultimate ASI Loader (a proxy name other than xlive.dll whose file exports IsUltimateASILoader), only among
 * the names whose bit is set in mask (bit i = jkiv_ual_names[i]; pass JkivExe.ual_imports: the ones the exe loads).
 * 1 found (name = its file name), 0 none. Read only. */
int jkiv_other_ual(const char *game_dir, unsigned mask, char *name, size_t cap);
/* r17 (console 2026-12-18: 1.0.8.0 with Ultimate ASI Loader alone stops with a fatal error, 0 frames): GTA IV 1.0.8.0
 * (IV image, imports xlive.dll) needs XLivelessAddon.asi (plugins/ or the folder, any letter case); JKIV lays its
 * own on at PLAY (engine set switch asi_loader). Bit set = missing: no xlive.dll and no addon, or xlive.dll is a UAL and no addon. Read only. */
enum { JKIV_IVREQ_XLIVELESS = 1 };
int jkiv_iv_requirements(const char *game_dir, const JkivExe *exe);
/* XLivelessAddon.asi in plugins/ or the game folder (any letter case): 1 yes */
int jkiv_has_xliveless(const char *game_dir);

/* Unix path -> "Z:\..." Windows path. 0 ok. */
int jkiv_win_path(const char *unix_path, char *out, size_t cap);

#endif
