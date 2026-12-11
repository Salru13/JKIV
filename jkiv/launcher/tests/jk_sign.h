/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2026 XxXJoker13XxX and contributors */
/* Tests only: sign a release.txt with the RFC 8032 test key (never the release key). */
#ifndef JK_SIGN_H
#define JK_SIGN_H
#include "../third_party/tweetnacl/tweetnacl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* RFC 8032 section 7.1, TEST 1 */
#define T1_SEED "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60"
#define T1_PK   "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"
#define T1_SIG  "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"

static __attribute__((unused)) void unhex(const char *h, unsigned char *out, size_t n)
{
    for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); out[i] = (unsigned char)v; }
}

static unsigned char test_pk[32], test_sk[64];

static __attribute__((unused)) void test_keys(void)
{
    unhex(T1_SEED, test_sk, 32);
    unhex(T1_PK, test_sk + 32, 32);
    unhex(T1_PK, test_pk, 32);
}

/* writes the raw 64-byte signature of the file txt to sig */
static __attribute__((unused)) void sign_file(const char *txt, const char *sig)
{
    FILE *f = fopen(txt, "rb");
    if (!f) { perror(txt); exit(2); }
    static unsigned char buf[1 << 20];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    unsigned char *sm = malloc(n + 64);
    unsigned long long smlen = 0;
    crypto_sign(sm, &smlen, buf, n, test_sk);
    f = fopen(sig, "wb");
    if (!f) { perror(sig); exit(2); }
    fwrite(sm, 1, 64, f);
    fclose(f);
    free(sm);
}
#endif
