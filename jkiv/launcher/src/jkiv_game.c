/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
#define _POSIX_C_SOURCE 200809L
#include "jkiv_game.h"
#include "jkiv_engine.h"
#include "jk_fs.h"
#include "jk_sha256.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define EXE_MAX (96u * 1024 * 1024)

static uint32_t rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* Ultimate ASI Loader's proxy names (its README); binkw32.dll is not one (VC ships the real Bink DLL) */
const char *const jkiv_ual_names[] = {
    "xlive.dll", "dinput8.dll", "dinput.dll", "dsound.dll", "d3d8.dll", "d3d9.dll", "d3d10.dll", "d3d11.dll", "d3d12.dll",
    "ddraw.dll", "dxgi.dll", "vorbisFile.dll", "winmm.dll", "wininet.dll", "winhttp.dll", "version.dll", "msacm32.dll", "msvfw32.dll", "x3daudio1_7.dll",
    "xinput1_1.dll", "xinput1_2.dll", "xinput1_3.dll", "xinput1_4.dll", "xinput9_1_0.dll", NULL };

/* file offset of an RVA through the section table; 0 when it is in none */
static size_t rva_off(const unsigned char *d, size_t len, uint32_t pe, uint32_t rva)
{
    uint16_t nsec = rd16(d + pe + 6), optsz = rd16(d + pe + 20);
    size_t sec = (size_t)pe + 24 + optsz;
    for (uint16_t i = 0; i < nsec && sec + 40 <= len; i++, sec += 40) {
        uint32_t vsz = rd32(d + sec + 8), va = rd32(d + sec + 12), rsz = rd32(d + sec + 16), raw = rd32(d + sec + 20);
        uint32_t span = vsz > rsz ? vsz : rsz;
        if (rva >= va && rva - va < span && (size_t)raw + (rva - va) < len) return (size_t)raw + (rva - va);
    }
    return 0;
}

/* r17: the import table's DLL names -> imports_xlive + ual_imports */
static void parse_imports(const unsigned char *d, size_t len, uint32_t pe, JkivExe *o)
{
    const unsigned char *opt = d + pe + 24;
    if ((size_t)pe + 24 + 96 + 16 > len || rd32(opt + 92) < 2) return;   /* NumberOfRvaAndSizes */
    uint32_t irva = rd32(opt + 96 + 8);
    if (!irva) return;
    size_t off = rva_off(d, len, pe, irva);
    for (int n = 0; off && off + 20 <= len && n < 512; n++, off += 20) {
        uint32_t name = rd32(d + off + 12);
        if (!name && !rd32(d + off) && !rd32(d + off + 16)) break;
        size_t no = rva_off(d, len, pe, name);
        if (!no) continue;
        char dll[64];
        size_t k = 0;
        while (no + k < len && d[no + k] && k + 1 < sizeof dll) { dll[k] = (char)d[no + k]; k++; }
        dll[k] = 0;
        for (int i = 0; jkiv_ual_names[i]; i++)
            if (!strcasecmp(dll, jkiv_ual_names[i])) o->ual_imports |= 1u << i;
    }
    o->imports_xlive = o->ual_imports & 1u;
}

void jkiv_exe_parse(const unsigned char *d, size_t len, JkivExe *o)
{
    memset(o, 0, sizeof *o);
    o->state = JKIV_EXE_BAD;
    snprintf(o->label, sizeof o->label, "Unsupported game file");
    if (!d || len < 0x200 || d[0] != 'M' || d[1] != 'Z') return;
    uint32_t pe = rd32(d + 0x3c);
    if (pe > len - 0x100 || memcmp(d + pe, "PE\0\0", 4) != 0) return;
    const unsigned char *opt = d + pe + 24;
    uint16_t magic = rd16(opt);
    if (magic != 0x10b) return;                 /* GTA IV is a 32-bit exe */
    o->soi = rd32(opt + 56);
    /* VS_FIXEDFILEINFO: signature 0xFEEF04BD, struct version, FileVersionMS, FileVersionLS */
    static const unsigned char sig[4] = { 0xBD, 0x04, 0xEF, 0xFE };
    for (size_t i = 0; i + 16 <= len; i += 4) {
        if (!memcmp(d + i, sig, 4)) {
            uint32_t ms = rd32(d + i + 8), ls = rd32(d + i + 12);
            o->v[0] = ms >> 16; o->v[1] = ms & 0xffff; o->v[2] = ls >> 16; o->v[3] = ls & 0xffff;
            o->has_version = 1;
            break;
        }
    }
    jk_sha256_hex(d, len, o->sha);
    o->state = JKIV_EXE_OK;
    o->size = (long long)len;
    parse_imports(d, len, pe, o);
    int v1080 = o->has_version && o->v[0] == 1 && o->v[1] == 0 && o->v[2] == 8 && o->v[3] == 0;
    if (v1080 && o->soi == JKIV_SOI_IV) { o->recommended = 1; o->variant = "iv"; }
    if (v1080 && o->soi == JKIV_SOI_VC) { o->recommended = 1; o->variant = "vc"; }
    /* r17: the Complete Edition (1.2.0.x) is refused at PLAY: by its version, its file size, or a 1.1+ exe without
     * the xlive.dll import (the CE dropped Games for Windows Live) */
    if (o->has_version && o->v[0] == 1 && o->v[1] == 2) o->complete_edition = 1;
    if ((long long)len == JKIV_CE_SIZE) o->complete_edition = 1;
    if (o->has_version && !o->imports_xlive && !(o->v[0] == 1 && o->v[1] == 0)) o->complete_edition = 1;
    if (o->complete_edition) { o->recommended = 0; o->variant = NULL; }
    if (!o->has_version)
        snprintf(o->label, sizeof o->label, "Unknown version");
    else if (o->complete_edition)
        snprintf(o->label, sizeof o->label, "Complete Edition %u.%u.%u.%u", o->v[0], o->v[1], o->v[2], o->v[3]);
    else
        snprintf(o->label, sizeof o->label, "%u.%u.%u.%u", o->v[0], o->v[1], o->v[2], o->v[3]);
}

/* <dir>/<name> in any letter case: 0 found (out), -1 none */
static int find_ci(const char *dir, const char *name, char *out, size_t cap)
{
    DIR *dp = opendir(dir);
    if (!dp) return -1;
    struct dirent *e;
    int rc = -1;
    while ((e = readdir(dp))) {
        if (!strcasecmp(e->d_name, name) && jk_fs_join(out, cap, dir, e->d_name) == 0) { rc = 0; break; }
    }
    closedir(dp);
    return rc;
}

int jkiv_exe_inspect(const char *game_dir, JkivExe *out)
{
    if (!game_dir || !out) return -1;
    memset(out, 0, sizeof *out);
    char exe[1024];
    if (find_ci(game_dir, "GTAIV.exe", exe, sizeof exe) != 0 || jk_fs_is_dir(exe)) {
        out->state = JKIV_EXE_NONE;
        snprintf(out->label, sizeof out->label, "No GTAIV.exe");
        return 0;
    }
    size_t len = 0;
    unsigned char *d = (unsigned char *)jk_fs_read(exe, EXE_MAX, &len);
    if (!d) {
        out->state = JKIV_EXE_BAD;
        snprintf(out->label, sizeof out->label, "Unsupported game file");
        return 0;
    }
    jkiv_exe_parse(d, len, out);
    free(d);
    return 0;
}

int jkiv_find_dir(const char *root, const char *leaf, char *out, size_t cap, char *other, size_t ocap)
{
    if (other && ocap) other[0] = 0;
    if (jk_fs_join(out, cap, root, leaf) != 0) return 0;
    DIR *dp = opendir(root);
    if (!dp) return 0;
    struct dirent *e;
    int n = 0;
    char first[1024] = "", second[1024] = "";
    while ((e = readdir(dp))) {
        if (strcasecmp(e->d_name, leaf)) continue;
        char p[1024];
        if (jk_fs_join(p, sizeof p, root, e->d_name) != 0 || !jk_fs_is_dir(p)) continue;
        if (n == 0) jkiv_cpy(first, sizeof first, p);
        else if (n == 1) jkiv_cpy(second, sizeof second, p);
        n++;
    }
    closedir(dp);
    if (n == 0) return 0;
    /* the exact spelling first, so the result never depends on directory order */
    if (n >= 2) {
        char exact[1024];
        if (jk_fs_join(exact, sizeof exact, root, leaf) == 0 && !strcmp(second, exact)) {
            char t[1024];
            jkiv_cpy(t, sizeof t, first); jkiv_cpy(first, sizeof first, second); jkiv_cpy(second, sizeof second, t);
        }
    }
    jkiv_cpy(out, cap, first);
    if (n >= 2) {
        if (other && ocap) jkiv_cpy(other, ocap, second);
        return -1;
    }
    return 1;
}

int jkiv_vc_requirements(const char *game_dir, const JkivExe *exe)
{
    int miss = 0;
    char p[1024];
    if (!game_dir || !jk_fs_is_dir(game_dir)) return JKIV_REQ_FOLDER | JKIV_REQ_EXE | JKIV_REQ_LOADER | JKIV_REQ_UPDATE;
    if (!exe || exe->state != JKIV_EXE_OK || !exe->variant || strcmp(exe->variant, "vc")) miss |= JKIV_REQ_EXE;
    if (find_ci(game_dir, "xlive.dll", p, sizeof p) != 0) miss |= JKIV_REQ_LOADER;
    if (find_ci(game_dir, "update", p, sizeof p) != 0 || !jk_fs_is_dir(p)) miss |= JKIV_REQ_UPDATE;
    return miss;
}

int jkiv_win_path(const char *u, char *out, size_t cap)
{
    if (!u || u[0] != '/' || !out || cap < 4) return -1;
    size_t n = 0;
    out[n++] = 'Z'; out[n++] = ':';
    for (const char *c = u; *c; c++) {
        if (n + 2 >= cap) return -1;
        out[n++] = *c == '/' ? '\\' : *c;
    }
    out[n] = 0;
    return 0;
}

int jkiv_asi_loader_present(const char *game_dir, const JkivExe *exe)
{
    char p[1024];
    if (!game_dir) return 0;
    for (int i = 0; jkiv_ual_names[i]; i++) {
        /* xlive.dll and dinput8.dll always count; another proxy name only when this exe imports it */
        if (i > 1 && !(exe && (exe->ual_imports & (1u << i)))) continue;
        if (find_ci(game_dir, jkiv_ual_names[i], p, sizeof p) == 0 && !jk_fs_is_dir(p)) return 1;
    }
    return 0;
}

/* r17: another file under an Ultimate ASI Loader proxy name (not xlive.dll) that is a UAL: its export name
 * IsUltimateASILoader is in the file. 1 found (name = its real file name), 0 none. Reads at most 16 MiB per file. */
/* the file is an Ultimate ASI Loader: its export name IsUltimateASILoader is in it (reads at most 16 MiB) */
static int is_ual(const char *path)
{
    static const char MARK[] = "IsUltimateASILoader";
    size_t len = 0;
    unsigned char *d = (unsigned char *)jk_fs_read(path, 16u << 20, &len);
    if (!d) return 0;
    int hit = 0;
    for (size_t k = 0; !hit && k + sizeof MARK - 1 <= len; k++)
        if (d[k] == 'I' && !memcmp(d + k, MARK, sizeof MARK - 1)) hit = 1;
    free(d);
    return hit;
}

int jkiv_other_ual(const char *game_dir, unsigned mask, char *name, size_t cap)
{
    if (name && cap) name[0] = 0;
    if (!game_dir) return 0;
    for (int i = 1; jkiv_ual_names[i]; i++) {
        char p[1024];
        if (!(mask & (1u << i))) continue;
        if (find_ci(game_dir, jkiv_ual_names[i], p, sizeof p) != 0 || jk_fs_is_dir(p) || !is_ual(p)) continue;
        const char *b = strrchr(p, '/');
        if (name && cap) jkiv_cpy(name, cap, b ? b + 1 : p);
        return 1;
    }
    return 0;
}

int jkiv_has_xliveless(const char *game_dir)
{
    char p[1024], pl[1024];
    if (!game_dir) return 0;
    if (find_ci(game_dir, "XLivelessAddon.asi", p, sizeof p) == 0 && !jk_fs_is_dir(p)) return 1;
    return find_ci(game_dir, "plugins", pl, sizeof pl) == 0 && jk_fs_is_dir(pl)
        && find_ci(pl, "XLivelessAddon.asi", p, sizeof p) == 0 && !jk_fs_is_dir(p);
}

int jkiv_iv_requirements(const char *game_dir, const JkivExe *exe)
{
    if (!game_dir || !exe || exe->state != JKIV_EXE_OK || !exe->recommended || !exe->variant || strcmp(exe->variant, "iv")
        || !exe->imports_xlive)
        return 0;
    if (jkiv_has_xliveless(game_dir)) return 0;
    char p[1024];
    if (find_ci(game_dir, "xlive.dll", p, sizeof p) != 0 || jk_fs_is_dir(p)) return JKIV_IVREQ_XLIVELESS;   /* nothing to run it */
    return is_ual(p) ? JKIV_IVREQ_XLIVELESS : 0;   /* a real xlive.dll (not a UAL) is the player's own setup */
}

/* r17 (tester crash 2026-12-18): plugins that pull in DLLs the PS4 cannot map late (flexible memory at 0) */
static int bad_plugin(const char *n)
{
    static const char *const NAMES[] = { "discord_rpc.asi", "ScriptHook.dll", "ScriptHookHook.dll", "ZMenuIV.asi", NULL };
    for (const char *const *s = NAMES; *s; s++) if (!strcasecmp(n, *s)) return 1;
    if (!strncasecmp(n, "ScriptHookDotNet", 16)) return 1;
    size_t l = strlen(n);
    return l > 8 && !strcasecmp(n + l - 8, ".net.dll");
}

int jkiv_plugin_check(const char *game_dir, char *list, size_t cap, int (*moved)(int where, const char *name))
{
    if (list && cap) list[0] = 0;
    if (!game_dir || !jk_fs_is_dir(game_dir)) return 0;
    static const char *const SUB[] = { "", "plugins", "scripts", NULL };
    int n = 0;
    for (const char *const *s = SUB; *s; s++) {
        char dir[1024];
        if (!(*s)[0]) jkiv_cpy(dir, sizeof dir, game_dir);
        else if (find_ci(game_dir, *s, dir, sizeof dir) != 0 || !jk_fs_is_dir(dir)) continue;
        DIR *dp = opendir(dir);
        if (!dp) continue;
        struct dirent *e;
        while ((e = readdir(dp))) {
            char p[1300];
            if (!bad_plugin(e->d_name) || (moved && moved((int)(s - SUB), e->d_name)) || jk_fs_join(p, sizeof p, dir, e->d_name) != 0 || jk_fs_is_dir(p)) continue;
            n++;
            if (list && cap) {
                char item[300];
                const char *sub = (*s)[0] ? strrchr(dir, '/') + 1 : "";   /* the folder's real spelling */
                snprintf(item, sizeof item, "%s%s%s", sub, sub[0] ? "/" : "", e->d_name);
                size_t l = strlen(list);
                if (l + strlen(item) + 3 < cap) snprintf(list + l, cap - l, "%s%s", l ? ", " : "", item);
            }
        }
        closedir(dp);
    }
    return n;
}
