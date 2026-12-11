/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* r13: the "Official Build" badge (jk_release_verify): Ed25519 over jkiv-files/release.txt, then
 * every listed file by SHA-256 (seed objects: present, named by their hash). */
#include "jk_test.h"
#include "jk_tmp.h"
#include "jk_release.h"
#include "jk_release_key.h"
#include "jk_ed25519.h"
#include "jk_fs.h"
#include "jk_sha256.h"
#include "jk_sign.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void ed25519_rfc8032_vector1(void)
{
    unsigned char sig[64];
    unhex(T1_SIG, sig, 64);
    CHECK_EQ(jk_ed25519_verify(sig, (const unsigned char *)"", 0, test_pk), 0);
    sig[10] ^= 1;
    CHECK(jk_ed25519_verify(sig, (const unsigned char *)"", 0, test_pk) != 0);
    sig[10] ^= 1;
    CHECK(jk_ed25519_verify(sig, (const unsigned char *)"x", 1, test_pk) != 0);
    /* the RFC signature is not one of the release key */
    CHECK(jk_ed25519_verify(sig, (const unsigned char *)"", 0, JK_RELEASE_PK) != 0);
}

static void sign_tree(const char *root)
{
    char t[600], s[600];
    snprintf(t, sizeof t, "%s/jkiv-files/release.txt", root);
    snprintf(s, sizeof s, "%s/jkiv-files/release.sig", root);
    sign_file(t, s);
}

static const char OBJ[] = "seed object bytes";

/* An /app0 tree: eboot.bin, sce_module/x.prx, jkiv-files/{engines/e.ini,seed/index.txt,seed/objects/<sha>},
 * with release.txt listing them; signed with the RFC test key when sign. */
static void make_tree(char *root, size_t cap, int sign)
{
    tmp_dir(root, cap);
    char osha[65], orel[128];
    jk_sha256_hex(OBJ, strlen(OBJ), osha);
    snprintf(orel, sizeof orel, "jkiv-files/seed/objects/%s", osha);
    tmp_put(root, "eboot.bin", "ELF eboot");
    tmp_put(root, "sce_module/x.prx", "prx");
    tmp_put(root, "jkiv-files/engines/e.ini", "fastwait = 0\n");
    tmp_put(root, "jkiv-files/seed/index.txt", "JKSEED 1\n");
    tmp_put(root, orel, OBJ);
    const char *rel[] = { "eboot.bin", "sce_module/x.prx", "jkiv-files/engines/e.ini", "jkiv-files/seed/index.txt", orel };
    char text[4096];
    size_t n = (size_t)snprintf(text, sizeof text, "JKIV-RELEASE 1\nbuild JKIV 1.00 r13\n");
    for (size_t i = 0; i < 5; i++) {
        char path[600], sha[65];
        snprintf(path, sizeof path, "%s/%s", root, rel[i]);
        jk_fs_sha256(path, sha, NULL);
        n += (size_t)snprintf(text + n, sizeof text - n, "%s  %s\n", sha, rel[i]);
    }
    tmp_put(root, "jkiv-files/release.txt", text);
    if (sign) sign_tree(root);
}

static void release_official(void)
{
    char root[256];
    make_tree(root, sizeof root, 1);
    JkRelease r;
    CHECK_EQ(jk_release_verify(root, test_pk, &r), 0);
    CHECK_EQ(r.state, JK_REL_OFFICIAL);
    CHECK_EQ(r.files, 5);
    CHECK(r.key_id && strlen(r.key_id) == 8);
    CHECK(r.version && !strcmp(r.version, "JKIV 1.00 r13"));
    CHECK(!strcmp(jk_release_word(&r), "official"));
    /* the same tree under the real release key: unofficial (the test key never makes an official build) */
    jk_release_verify(root, JK_RELEASE_PK, &r);
    CHECK_EQ(r.state, JK_REL_UNOFFICIAL);
    CHECK(r.reason != NULL);
    tmp_rm_rf(root);
}

static void release_key_is_the_owners(void)
{
    JkRelease r;
    char root[256];
    tmp_dir(root, sizeof root);
    jk_release_verify(root, JK_RELEASE_PK, &r);
    CHECK(r.key_id && !strcmp(r.key_id, "AC6DB37B"));        /* the key of the owner's other launchers */
    tmp_rm_rf(root);
}

static void release_file_changed(void)
{
    const char *which[] = { "jkiv-files/engines/e.ini", "eboot.bin", "sce_module/x.prx", "jkiv-files/seed/index.txt" };
    for (int i = 0; i < 4; i++) {
        char root[256];
        make_tree(root, sizeof root, 1);
        tmp_put(root, which[i], "tampered");
        JkRelease r;
        jk_release_verify(root, test_pk, &r);
        CHECK_EQ(r.state, JK_REL_CHANGED);
        CHECK_EQ(r.changed, 1);
        CHECK(!strcmp(jk_release_word(&r), "changed"));
        tmp_rm_rf(root);
    }
    /* a missing file counts too */
    char root[256], p[600];
    make_tree(root, sizeof root, 1);
    snprintf(p, sizeof p, "%s/sce_module/x.prx", root);
    unlink(p);
    JkRelease r;
    jk_release_verify(root, test_pk, &r);
    CHECK_EQ(r.state, JK_REL_CHANGED);
    tmp_rm_rf(root);
}

static void release_seed_object_present_only(void)
{
    char root[256], osha[65], orel[160], p[600];
    jk_sha256_hex(OBJ, strlen(OBJ), osha);
    snprintf(orel, sizeof orel, "jkiv-files/seed/objects/%s", osha);
    make_tree(root, sizeof root, 1);
    snprintf(p, sizeof p, "%s/%s", root, orel);
    unlink(p);
    JkRelease r;
    jk_release_verify(root, test_pk, &r);
    CHECK_EQ(r.state, JK_REL_CHANGED);                     /* gone: changed */
    CHECK_EQ(r.changed, 1);
    tmp_rm_rf(root);
    /* a seed file not named by its hash is hashed like every other file */
    tmp_dir(root, sizeof root);
    tmp_put(root, "jkiv-files/seed/objects/readme", "a");
    char sha[65], text[400];
    jk_sha256_hex("b", 1, sha);
    snprintf(text, sizeof text, "JKIV-RELEASE 1\nbuild X\n%s  jkiv-files/seed/objects/readme\n", sha);
    tmp_put(root, "jkiv-files/release.txt", text);
    sign_tree(root);
    jk_release_verify(root, test_pk, &r);
    CHECK_EQ(r.state, JK_REL_CHANGED);
    tmp_rm_rf(root);
}

static void release_no_sig(void)
{
    char root[256];
    make_tree(root, sizeof root, 0);
    JkRelease r;
    jk_release_verify(root, test_pk, &r);
    CHECK_EQ(r.state, JK_REL_UNOFFICIAL);
    CHECK(r.reason == NULL);                              /* "No signature was found..." */
    CHECK(!strcmp(jk_release_word(&r), "unofficial"));
    tmp_rm_rf(root);
}

static void release_bad_sig(void)
{
    char root[256], buf[4096];
    make_tree(root, sizeof root, 1);
    tmp_get(root, "jkiv-files/release.txt", buf, sizeof buf);
    buf[40] = buf[40] == '1' ? '2' : '1';                 /* the list edited after signing */
    tmp_put(root, "jkiv-files/release.txt", buf);
    JkRelease r;
    jk_release_verify(root, test_pk, &r);
    CHECK_EQ(r.state, JK_REL_UNOFFICIAL);
    CHECK(r.reason != NULL);
    tmp_rm_rf(root);
    /* a short signature file */
    make_tree(root, sizeof root, 0);
    tmp_put(root, "jkiv-files/release.sig", "short");
    jk_release_verify(root, test_pk, &r);
    CHECK_EQ(r.state, JK_REL_UNOFFICIAL);
    tmp_rm_rf(root);
}

static void release_bad_list_refused(void)
{
    static const char *const BODY[] = { "%s  ../outside\n", "%s  /etc/passwd\n", "%s jkiv-files/one-space\n" };
    for (int i = 0; i < 3; i++) {
        char root[256], text[600], line[300], sha[65];
        tmp_dir(root, sizeof root);
        jk_sha256_hex("x", 1, sha);
        snprintf(line, sizeof line, BODY[i], sha);
        snprintf(text, sizeof text, "JKIV-RELEASE 1\nbuild X\n%s", line);
        tmp_put(root, "jkiv-files/release.txt", text);
        sign_tree(root);
        JkRelease r;
        jk_release_verify(root, test_pk, &r);
        CHECK_EQ(r.state, JK_REL_UNOFFICIAL);
        CHECK(r.reason != NULL);
        tmp_rm_rf(root);
    }
    /* another product's header is not a JKIV release */
    char root[256], text[300], sha[65], p[600];
    tmp_dir(root, sizeof root);
    tmp_put(root, "jkiv-files/a", "a");
    snprintf(p, sizeof p, "%s/jkiv-files/a", root);
    jk_fs_sha256(p, sha, NULL);
    snprintf(text, sizeof text, "JKPRO-RELEASE 1\nbuild X\n%s  jkiv-files/a\n", sha);
    tmp_put(root, "jkiv-files/release.txt", text);
    sign_tree(root);
    JkRelease r;
    jk_release_verify(root, test_pk, &r);
    CHECK_EQ(r.state, JK_REL_UNOFFICIAL);
    tmp_rm_rf(root);
}

int main(void)
{
    test_keys();
    RUN(ed25519_rfc8032_vector1);
    RUN(release_official);
    RUN(release_key_is_the_owners);
    RUN(release_file_changed);
    RUN(release_seed_object_present_only);
    RUN(release_no_sig);
    RUN(release_bad_sig);
    RUN(release_bad_list_refused);
    return jk_test_report("test_release");
}
