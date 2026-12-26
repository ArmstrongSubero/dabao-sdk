/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host build that prints the expected outputs for pq_bench
 * Built and run by gen_vectors.py.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>

#define ROVARI_PQ_ALL_SETS

#include "../mlkem/mlkem_all.c"
#include "../mldsa/mldsa_all.c"
#include "../mlkem/mlkem_all.h"
#include "../mldsa/mldsa_all.h"

int randombytes(uint8_t *out, size_t outlen)
{
    (void)out;
    (void)outlen;
    return -1;
}

static size_t unhex(const char *s, uint8_t *out)
{
    size_t n = 0;
    while (s[0] && s[1]) {
        unsigned v;
        sscanf(s, "%2x", &v);
        out[n++] = (uint8_t)v;
        s += 2;
    }
    return n;
}

static void put(const char *name, int set, const uint8_t *b, size_t n)
{
    printf("%s%d ", name, set);
    for (size_t i = 0; i < n; i++)
        printf("%02x", b[i]);
    printf("\n");
}

static uint8_t kseed[64], kcoins[32], dseed[32], rnd[32], msg[256];
static size_t mlen;

#define KEM_SET(N)                                                            \
    do {                                                                      \
        static uint8_t pk[MLKEM##N##_PUBLICKEYBYTES];                         \
        static uint8_t sk[MLKEM##N##_SECRETKEYBYTES];                         \
        static uint8_t ct[MLKEM##N##_CIPHERTEXTBYTES];                        \
        static uint8_t ss[MLKEM##N##_BYTES], ss2[MLKEM##N##_BYTES];           \
        if (rovari_mlkem##N##_keypair_derand(pk, sk, kseed) != 0) return 2;   \
        if (rovari_mlkem##N##_enc_derand(ct, ss, pk, kcoins) != 0) return 3;  \
        if (rovari_mlkem##N##_dec(ss2, ct, sk) != 0) return 4;                \
        if (memcmp(ss, ss2, sizeof(ss)) != 0) return 5;                       \
        put("kem_pk", N, pk, sizeof(pk));                                     \
        put("kem_sk", N, sk, sizeof(sk));                                     \
        put("kem_ct", N, ct, sizeof(ct));                                     \
        put("kem_ss", N, ss, sizeof(ss));                                     \
        ct[0] ^= 1u;                                                          \
        if (rovari_mlkem##N##_dec(ss2, ct, sk) != 0) return 6;                \
        put("kem_ss_reject", N, ss2, sizeof(ss2));                            \
    } while (0)

#define DSA_SET(N)                                                            \
    do {                                                                      \
        static uint8_t pk[MLDSA##N##_PUBLICKEYBYTES];                         \
        static uint8_t sk[MLDSA##N##_SECRETKEYBYTES];                         \
        static uint8_t sig[MLDSA##N##_BYTES];                                 \
        const uint8_t pre[2] = { 0, 0 };                                      \
        if (rovari_mldsa##N##_keypair_internal(pk, sk, dseed) != 0) return 7; \
        if (rovari_mldsa##N##_signature_internal(sig, msg, mlen, pre,         \
                                                 sizeof(pre), rnd, sk, 0) != 0) \
            return 8;                                                         \
        if (rovari_mldsa##N##_verify(sig, msg, mlen, NULL, 0, pk) != 0)       \
            return 9;                                                         \
        put("dsa_pk", N, pk, sizeof(pk));                                     \
        put("dsa_sk", N, sk, sizeof(sk));                                     \
        put("dsa_sig", N, sig, sizeof(sig));                                  \
    } while (0)

int main(int argc, char **argv)
{
    if (argc != 5) {
        fprintf(stderr, "usage: gen_vectors kseed64 kcoins32 dseed32 msg\n");
        return 1;
    }
    unhex(argv[1], kseed);
    unhex(argv[2], kcoins);
    unhex(argv[3], dseed);
    mlen = unhex(argv[4], msg);
    memset(rnd, 0, sizeof(rnd));

    KEM_SET(512);
    KEM_SET(768);
    KEM_SET(1024);
    DSA_SET(44);
    DSA_SET(65);
    DSA_SET(87);
    return 0;
}
