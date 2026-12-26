/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * One Keccak-f[1600] on the SCE hash engine
 *
 * Lanes go in and come out high word first.
 * The SHA-2 drivers leave the SHA3 tables out, so INIT runs again unless
 * the engine still holds SHA3 from the last start here.
 */

#ifndef ROVARI_SCE_KECCAK_H
#define ROVARI_SCE_KECCAK_H

#include <stdint.h>
#include "bao/platform.h"
#include "hardware/regs/sce.h"
#include "sce_hash_consts.h"

#define ROVARI_SCE_HASH_FUNC_SHA3  0x06u
#define ROVARI_SCE_POLL_LIMIT      1000000u

/* Set while something else has the SCE, callers then use the CPU */
static int rovari_sce_keccak_hold;

static int rovari_sce_hash_run(uint32_t func, int wait)
{
    uint32_t poll;

    HASH_OPT1 = 0;
    HASH_OPT2 = 0;
    HASH_OPT3 = 0;

    for (uint32_t i = 0; i < 8; i++)
        HASH_SEGPTR(i) = 0;

    HASH_CRFUNC = func;
    HASH_FR = 0x7F;
    memory_fence();
    HASH_AR = 0x5A;
    memory_fence();

    if (!wait)
        return 0;

    for (poll = 0; poll < ROVARI_SCE_POLL_LIMIT && !(HASH_FR & 0x01); poll++) {
    }

    if (!(HASH_FR & 0x01))
        return -1;

    HASH_FR = 0x7F;
    memory_fence();
    return 0;
}

/* Load the tables again on the next start, call it after a PKE call */
__attribute__((unused))
static void rovari_sce_keccak_forget(void)
{
    SCE_SUBCLKEN |= SCE_CLK_HASH;
    memory_fence();
    HASH_CRFUNC = 0;
    memory_fence();
}

/* Loads the tables, puts lanes in MSG and starts the permutation. */
static int rovari_sce_keccak_start(const uint64_t *lanes)
{
    volatile uint32_t *ram = HASH_LKEY_BUF;
    volatile uint32_t *msg = HASH_MSG_BUF;

    if (rovari_sce_keccak_hold)
        return -1;

    SCE_SCEMODE = 0;
    SCE_SUBCLKEN |= SCE_CLK_HASH;
    memory_fence();

    if ((HASH_CRFUNC & 0xFFu) != ROVARI_SCE_HASH_FUNC_SHA3) {
        for (uint32_t i = 0; i < ROVARI_SCE_HASH_CONST_WORDS; i++)
            ram[i] = rovari_sce_hash_consts[i];

        if (rovari_sce_hash_run(0xFFu, 1) != 0)
            return -1;
    }

    for (uint32_t i = 0; i < 25; i++) {
        msg[2 * i] = (uint32_t)(lanes[i] >> 32);
        msg[2 * i + 1] = (uint32_t)lanes[i];
    }

    return rovari_sce_hash_run(ROVARI_SCE_HASH_FUNC_SHA3, 0);
}

/* Waits for the permutation and writes the result over lanes. */
static int rovari_sce_keccak_finish(uint64_t *lanes)
{
    volatile uint32_t *out = HASH_OUT_BUF;
    uint32_t poll;

    for (poll = 0; poll < ROVARI_SCE_POLL_LIMIT && !(HASH_FR & 0x01); poll++) {
    }

    if (!(HASH_FR & 0x01))
        return -1;

    HASH_FR = 0x7F;
    memory_fence();

    for (uint32_t i = 0; i < 25; i++)
        lanes[i] = ((uint64_t)out[2 * i] << 32) | out[2 * i + 1];

    return 0;
}

#endif
