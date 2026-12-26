/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Key vault, machine mode half
 *
 * Record at KEYVAULT_BASE, 136 bytes
 *   0    4   magic "BKV1"
 *   4    4   curve, PKE_SECP256R1
 *   8    32  private key, big endian
 *   40   64  public key, x then y
 *   104  32  SHA256 of bytes 0 to 103
 */

#include <stdint.h>
#include "bao/stdlib.h"
#include "hardware/trng.h"
#include "hardware/pke.h"
#include "hardware/sha.h"
#include "hardware/sign.h"
#define RRAM_DRIVER_IMPL
#include "hardware/rram.h"
#include "bao_keyvault.h"

#ifndef BAO_MMU_MACHINE_SIDE
#error "bao_keyvault.c is built with bao_mmu_mside.h forced in (bao_flash.sh does this)"
#endif

#define REC_MAGIC    0x31564B42u   /* "BKV1" */
#define REC_BODY     104u
#define REC_SIZE     136u
#define OFF_PRIV     8u
#define OFF_PUB      40u
#define OFF_SUM      104u

static const volatile uint8_t *const s_vault = (const volatile uint8_t *)KEYVAULT_BASE;

static void wipe(void *p, uint32_t n)
{
    volatile uint8_t *v = (volatile uint8_t *)p;

    while (n--)
        *v++ = 0;
}

static uint32_t rd32(const volatile uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int all_bytes(const volatile uint8_t *p, uint32_t n, uint8_t v)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        if (p[i] != v)
            return 0;
    return 1;
}

static int sum_of(const uint8_t *body, uint8_t sum[32])
{
    sha256_ctx_t ctx;

    if (sha256_stream_init(&ctx) != 0 || sha256_stream_update(&ctx, body, REC_BODY) != 0 ||
        sha256_stream_final(&ctx, sum) != 0)
        return -1;
    return 0;
}

static int record_good(void)
{
    uint8_t sum[32];
    uint32_t i;
    int same = 1;

    if (rd32(s_vault) != REC_MAGIC || rd32(s_vault + 4) != (uint32_t)PKE_SECP256R1)
        return 0;
    if (sum_of((const uint8_t *)KEYVAULT_BASE, sum) != 0)
        return 0;
    for (i = 0; i < 32u; i++)
        if (sum[i] != s_vault[OFF_SUM + i])
            same = 0;
    return same;
}

int keyvault_status(void)
{
    if (record_good())
        return KEYVAULT_OK;
    if (all_bytes(s_vault, REC_SIZE, 0x00) || all_bytes(s_vault, REC_SIZE, 0xFF))
        return KEYVAULT_EMPTY;
    return KEYVAULT_ERR_NOKEY;
}

int keyvault_generate(void)
{
    uint8_t rec[REC_SIZE];
    uint32_t words[8];
    uint32_t i, tries;
    int rc = KEYVAULT_ERR_HW;

    if (keyvault_status() != KEYVAULT_EMPTY)
        return KEYVAULT_ERR_EXISTS;

    trng_init();
    for (i = 0; i < REC_SIZE; i++)
        rec[i] = 0;
    rec[0] = 'B'; rec[1] = 'K'; rec[2] = 'V'; rec[3] = '1';
    rec[4] = (uint8_t)PKE_SECP256R1;

    for (tries = 0; tries < 8u; tries++) {
        if (trng_generate(words, 8) != 0)
            break;
        for (i = 0; i < 32u; i++)
            rec[OFF_PRIV + i] = (uint8_t)(words[i / 4u] >> (8u * (i % 4u)));
        if (ecdsa_public_key(PKE_SECP256R1, rec + OFF_PRIV, rec + OFF_PUB) == SIGN_OK) {
            rc = KEYVAULT_OK;
            break;
        }
    }

    if (rc == KEYVAULT_OK) {
        if (sum_of(rec, rec + OFF_SUM) != 0 ||
            rram_write(KEYVAULT_BASE, rec, REC_SIZE) != 0 || !record_good())
            rc = KEYVAULT_ERR_HW;
    }

    wipe(words, sizeof(words));
    wipe(rec, sizeof(rec));
    return rc;
}

int keyvault_public_key(uint8_t pub[64])
{
    uint32_t i;

    if (pub == 0)
        return KEYVAULT_ERR_ARG;
    if (!record_good())
        return KEYVAULT_ERR_NOKEY;
    for (i = 0; i < 64u; i++)
        pub[i] = s_vault[OFF_PUB + i];
    return KEYVAULT_OK;
}

int keyvault_sign_hash(const uint8_t hash[32], uint8_t sig[64])
{
    if (hash == 0 || sig == 0)
        return KEYVAULT_ERR_ARG;
    if (!record_good())
        return KEYVAULT_ERR_NOKEY;
    if (ecdsa_sign_hash(PKE_SECP256R1, (const uint8_t *)(KEYVAULT_BASE + OFF_PRIV),
                        SIGN_SHA256, hash, 32, sig) != SIGN_OK)
        return KEYVAULT_ERR_HW;
    return KEYVAULT_OK;
}

int keyvault_destroy(uint32_t magic)
{
    uint8_t zero[RRAM_PAGE_SIZE];
    uint32_t a;

    if (magic != KEYVAULT_DESTROY_MAGIC)
        return KEYVAULT_ERR_ARG;
    for (a = 0; a < RRAM_PAGE_SIZE; a++)
        zero[a] = 0;
    for (a = KEYVAULT_BASE; a < KEYVAULT_BASE + REC_SIZE + RRAM_PAGE_SIZE; a += RRAM_PAGE_SIZE)
        if (rram_write_page(a & ~(RRAM_PAGE_SIZE - 1u), zero) != 0)
            return KEYVAULT_ERR_HW;
    return all_bytes(s_vault, REC_SIZE, 0x00) ? KEYVAULT_OK : KEYVAULT_ERR_HW;
}
