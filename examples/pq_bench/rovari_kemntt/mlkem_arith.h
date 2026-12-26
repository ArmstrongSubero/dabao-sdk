/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * NTT backend for mlkem-native, uses kem_ntt_rv32.h
 * Turned on by ROVARI_PQ_KEM_NTT_ASM.
 */

#ifndef ROVARI_MLKEM_ARITH_H
#define ROVARI_MLKEM_ARITH_H

#define MLK_ARITH_BACKEND_ROVARI_RV32

#define MLK_USE_NATIVE_NTT
#define MLK_USE_NATIVE_INTT

#if !defined(__ASSEMBLER__)
#include "../mlkem/src/native/api.h"
#include "kem_ntt_rv32.h"

MLK_MUST_CHECK_RETURN_VALUE
static MLK_INLINE int mlk_ntt_native(int16_t data[MLKEM_N])
{
    rovari_kem_ntt_rv32(data);
    return MLK_NATIVE_FUNC_SUCCESS;
}

MLK_MUST_CHECK_RETURN_VALUE
static MLK_INLINE int mlk_intt_native(int16_t data[MLKEM_N])
{
    rovari_kem_invntt_rv32(data);
    return MLK_NATIVE_FUNC_SUCCESS;
}
#endif

#endif
