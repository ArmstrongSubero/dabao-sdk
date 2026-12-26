/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * One SHA-256 compression on the SCE hash engine
 *
 * v[0..7] is the state and v[8..23] the block, big endian bytes.
 * HASH_OPT3 bits 4, 5 and 7 do the byte swap in the DMA.
 * The IV calls start from one saved state, for hashes with the same
 * PK.seed. Call set_iv again after any SDK SHA call.
 */

#ifndef ROVARI_SCE_SHA256_H
#define ROVARI_SCE_SHA256_H

#include <stdint.h>
#include "hardware/regs/sce.h"

#define ROVARI_SCE_POLL      200000
#define ROVARI_SCE_LTX       ((1u << 4) | (1u << 5) | (1u << 7))

static const uint32_t rovari_sce_sha256_const[72] = {
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static int rovari_sce_sha256_ready;

__attribute__((unused))
static int rovari_sce_wait(void)
{
    int poll;

    for (poll = 0; poll < ROVARI_SCE_POLL && !(HASH_FR & 0x01u); poll++) {
    }
    if (!(HASH_FR & 0x01u))
        return -1;

    HASH_FR = 0x7Fu;
    return 0;
}

/* Clocks the engine and puts the SHA-256 constants in it. */
__attribute__((unused))
static int rovari_sce_sha256_setup(void)
{
    SCE_SCEMODE = 0;
    SCE_SUBCLKEN |= SCE_CLK_HASH;
    memory_fence();

    for (uint32_t i = 0; i < 72; i++)
        HASH_LKEY_BUF[i] = rovari_sce_sha256_const[i];

    HASH_OPT1 = 0;
    HASH_OPT2 = 0;
    HASH_OPT3 = 0;
    for (uint32_t i = 0; i < 8; i++)
        HASH_SEGPTR(i) = 0;
    HASH_CRFUNC = HASH_FUNC_INIT;
    HASH_FR = 0x7Fu;
    memory_fence();
    HASH_AR = 0x5Au;
    memory_fence();

    if (rovari_sce_wait() != 0)
        return -1;

    rovari_sce_sha256_ready = 1;
    return 0;
}

/* Loads v into the engine and starts it. Returns 0 if it started. */
__attribute__((unused))
static int rovari_sce_sha256_start(const uint32_t *v)
{
    if (!rovari_sce_sha256_ready && rovari_sce_sha256_setup() != 0)
        return -1;

    for (uint32_t i = 0; i < 8; i++)
        HASH_OUT_BUF[i] = v[i];
    for (uint32_t i = 0; i < 16; i++)
        HASH_MSG_BUF[i] = v[8 + i];

    HASH_OPT1 = 0;
    HASH_OPT2 = 0;
    HASH_OPT3 = ROVARI_SCE_LTX;
    for (uint32_t i = 0; i < 8; i++)
        HASH_SEGPTR(i) = 0;
    HASH_CRFUNC = HASH_FUNC_SHA256;
    HASH_FR = 0x7Fu;
    memory_fence();
    HASH_AR = 0x5Au;
    memory_fence();

    return 0;
}

/* Waits for the engine and writes the new state to v. Returns 0 if done. */
__attribute__((unused))
static int rovari_sce_sha256_finish(uint32_t *v)
{
    if (rovari_sce_wait() != 0)
        return -1;

    for (uint32_t i = 0; i < 8; i++)
        v[i] = HASH_OUT_BUF[i];

    return 0;
}

/* Load a state as the initial value. Returns 0 on success. */
__attribute__((unused))
static int rovari_sce_sha256_set_iv(const uint32_t *st)
{
    SCE_SCEMODE = 0;
    SCE_SUBCLKEN |= SCE_CLK_HASH;
    memory_fence();

    for (uint32_t i = 0; i < 8; i++) {
        const uint8_t *b = (const uint8_t *)&st[i];

        HASH_LKEY_BUF[i] = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16)
                         | ((uint32_t)b[2] << 8) | (uint32_t)b[3];
    }
    for (uint32_t i = 8; i < 72; i++)
        HASH_LKEY_BUF[i] = rovari_sce_sha256_const[i];

    HASH_OPT1 = 0;
    HASH_OPT2 = 0;
    HASH_OPT3 = 0;
    for (uint32_t i = 0; i < 8; i++)
        HASH_SEGPTR(i) = 0;
    HASH_CRFUNC = HASH_FUNC_INIT;
    HASH_FR = 0x7Fu;
    memory_fence();
    HASH_AR = 0x5Au;
    memory_fence();

    if (rovari_sce_wait() != 0)
        return -1;

    rovari_sce_sha256_ready = 1;

    HASH_OPT2 = HASH_OPT2_IFSTART;
    HASH_OPT3 = (1u << 4) | (1u << 7);
    HASH_CRFUNC = HASH_FUNC_SHA256;
    memory_fence();
    return 0;
}

/*
 * Start one block from the initial value
 * Only the changed words are written, the engine leaves MSG as it was.
 */
__attribute__((unused))
static void rovari_sce_sha256_start_iv(const uint32_t *msg, uint32_t slot,
                                       uint32_t first, uint32_t count)
{
    volatile uint32_t *dst = HASH_MSG_BUF + slot;

    for (uint32_t i = first; i < first + count; i++)
        dst[i] = msg[i];

    HASH_FR = 0x7Fu;
    memory_fence();
    HASH_AR = 0x5Au;
    memory_fence();
}

/* Waits and copies the first words of the new state to out. */
__attribute__((unused))
static int rovari_sce_sha256_finish_iv(uint32_t *out, uint32_t words)
{
    if (rovari_sce_wait() != 0)
        return -1;

    for (uint32_t i = 0; i < words; i++)
        out[i] = HASH_OUT_BUF[i];

    return 0;
}

#endif
