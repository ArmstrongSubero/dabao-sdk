/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Keccak backend for mlkem-native
 * ROVARI_PQ_KECCAK_ASM uses the assembly in keccak_rv32.h.
 * ROVARI_PQ_SCE_KECCAK sends every fourth state to the SCE.
 */

#ifndef ROVARI_MLKEM_BACKEND_H
#define ROVARI_MLKEM_BACKEND_H

#if defined(ROVARI_PQ_KECCAK_ASM)
#define MLK_USE_NATIVE_FIPS202_X1
#endif

#if defined(ROVARI_PQ_SCE_KECCAK)
#define MLK_USE_NATIVE_FIPS202_X4
#endif

#if !defined(__ASSEMBLER__)
#include "../mlkem/src/fips202/native/api.h"

#if defined(ROVARI_PQ_KECCAK_ASM)
#include "keccak_rv32.h"
#define ROVARI_MLK_PERMUTE(s) rovari_keccakf1600_rv32(s)

MLK_MUST_CHECK_RETURN_VALUE
static MLK_INLINE int mlk_keccak_f1600_x1_native(uint64_t *state)
{
    rovari_keccakf1600_rv32(state);
    return MLK_NATIVE_FUNC_SUCCESS;
}
#else
static void mlk_keccakf1600_permute_c(uint64_t *state);
#define ROVARI_MLK_PERMUTE(s) mlk_keccakf1600_permute_c(s)
#endif

#if defined(ROVARI_PQ_SCE_KECCAK)
#include "sce_keccak.h"

MLK_MUST_CHECK_RETURN_VALUE
static MLK_INLINE int mlk_keccak_f1600_x4_native(uint64_t *state)
{
    int on_sce = rovari_sce_keccak_start(state + 75) == 0;

    ROVARI_MLK_PERMUTE(state);
    ROVARI_MLK_PERMUTE(state + 25);
    ROVARI_MLK_PERMUTE(state + 50);

    if (!on_sce || rovari_sce_keccak_finish(state + 75) != 0)
        ROVARI_MLK_PERMUTE(state + 75);

    return MLK_NATIVE_FUNC_SUCCESS;
}
#endif

#endif

#endif
