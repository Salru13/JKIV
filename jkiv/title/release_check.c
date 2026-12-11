/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/*
 * make_pkg.sh (r13): runs the launcher's own release check (jk_release_verify) on a tree that mirrors the package
 * (<app_root>/eboot.bin, sce_module/, win/, jkiv-files/...).
 *
 *   release_check <app_root>             the real release key: exit 0 only for OFFICIAL
 *   release_check <app_root> --rehearse  signs release.txt with the RFC 8032 test key into <app_root>/jkiv-files/
 *                                        release.sig (the mirror only) and checks with the test key: exit 0 when the
 *                                        list parses and every file is at its hash (what the owner's signature
 *                                        will meet). The test key never makes an official package.
 */
#include "jk_release.h"
#include "jk_release_key.h"
#include "jk_fs.h"
#include "../launcher/third_party/tweetnacl/tweetnacl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void unhex(const char *h, unsigned char *out, size_t n)
{
    for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); out[i] = (unsigned char)v; }
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: release_check <app_root> [--rehearse]\n"); return 2; }
    const char *root = argv[1];
    int rehearse = argc > 2 && !strcmp(argv[2], "--rehearse");
    const unsigned char *pk = JK_RELEASE_PK;
    unsigned char tpk[32], tsk[64];
    if (rehearse) {
        unhex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", tsk, 32);
        unhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", tsk + 32, 32);
        memcpy(tpk, tsk + 32, 32);
        pk = tpk;
        char txt[1024], sig[1024];
        snprintf(txt, sizeof txt, "%s/jkiv-files/release.txt", root);
        snprintf(sig, sizeof sig, "%s/jkiv-files/release.sig", root);
        size_t n = 0;
        char *text = jk_fs_read(txt, 4u << 20, &n);
        if (!text) { fprintf(stderr, "release_check: no %s\n", txt); return 2; }
        unsigned char *sm = malloc(n + 64);
        unsigned long long smlen = 0;
        crypto_sign(sm, &smlen, (const unsigned char *)text, n, tsk);
        FILE *f = fopen(sig, "wb");
        if (!f || fwrite(sm, 1, 64, f) != 64) { fprintf(stderr, "release_check: cannot write %s\n", sig); return 2; }
        fclose(f);
        free(sm); free(text);
    }
    JkRelease r;
    jk_release_verify(root, pk, &r);
    printf("release_check%s: %s files=%d changed=%d build=%s key=%s%s%s\n", rehearse ? " (test key)" : "", jk_release_word(&r),
           r.files, r.changed, r.version ? r.version : "-", r.key_id ? r.key_id : "-", r.reason ? " reason=" : "",
           r.reason ? r.reason : "");
    return r.state == JK_REL_OFFICIAL ? 0 : 1;
}
