/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/*
 * The "Official Build" badge (r13, ported from the owner's other launcher). The package carries
 * <app_root>/jkiv-files/release.txt:
 *
 *   JKIV-RELEASE 1
 *   build <build id>
 *   <sha256>  <path relative to app_root>      (eboot.bin, the title and engine prx files, every
 *                                              file under jkiv-files/)
 *
 * and release.sig, the raw 64-byte Ed25519 signature of release.txt by the owner's release key
 * (made by the owner offline, never by a build script). OFFICIAL: the signature checks with pk
 * and every listed file is there at its hash; CHANGED: signed, but files differ (out->changed of
 * them); UNOFFICIAL: no signature, or it does not check. Nothing is ever turned off by the result.
 *
 * Seed objects (jkiv-files/seed/objects/<sha256>) are named by their own hash and jk_seed checks
 * that hash on every copy into a prefix, so here they are only checked to be there (hashing the
 * ~300 MB seed at every start would hold the launcher for seconds).
 */
#ifndef JK_RELEASE_H
#define JK_RELEASE_H

typedef enum JkReleaseState { JK_REL_UNOFFICIAL = 0, JK_REL_OFFICIAL, JK_REL_CHANGED } JkReleaseState;
typedef struct JkRelease {
    JkReleaseState state;
    const char *version;      /* the signed build line, may be NULL */
    const char *key_label;    /* "JKIV release key", may be NULL */
    const char *key_id;       /* first 8 hex of sha256(pk), upper case; may be NULL */
    const char *reason;       /* UNOFFICIAL: one line why; NULL: no signature */
    int changed;              /* CHANGED: how many files differ */
    int files;                /* how many files the signed list has */
} JkRelease;

#define JK_RELEASE_HEADER "JKIV-RELEASE 1"
#define JK_RELEASE_FILES "jkiv-files"

/* Fills out (its strings point to static storage). 0 always (the state says it). */
int jk_release_verify(const char *app_root, const unsigned char pk[32], JkRelease *out);
/* The same with another files folder and header line. */
int jk_release_verify_in(const char *app_root, const char *files_dir, const char *header, const unsigned char pk[32],
                         JkRelease *out);
/* "official" / "changed" / "unofficial" (support bundle, logs) */
const char *jk_release_word(const JkRelease *r);
#endif
