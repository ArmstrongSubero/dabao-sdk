/*
 * kem_ntt_rv32.h  ML-KEM NTT and inverse NTT in RV32IM assembly, made by gen_kem_ntt.py, do not edit
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Same steps and results as mlk_poly_ntt_c and mlk_poly_invntt_tomont_c
 * in mlkem-native. Zetas from mlkem/src/zetas.inc.
 */

#ifndef ROVARI_KEM_NTT_RV32_H
#define ROVARI_KEM_NTT_RV32_H

#include <stdint.h>

__attribute__((used, aligned(4)))
const int16_t rovari_kem_zetas[128] = {
    -1044, -758, -359, -1517, 1493, 1422, 287, 202, -171, 622, 1577, 182,
    962, -1202, -1474, 1468, 573, -1325, 264, 383, -829, 1458, -1602, -130,
    -681, 1017, 732, 608, -1542, 411, -205, -1571, 1223, 652, -552, 1015,
    -1293, 1491, -282, -1544, 516, -8, -320, -666, -1618, -1162, 126, 1469,
    -853, -90, -271, 830, 107, -1421, -247, -951, -398, 961, -1508, -725,
    448, -1065, 677, -1275, -1103, 430, 555, 843, -1251, 871, 1550, 105,
    422, 587, 177, -235, -291, -460, 1574, 1653, -246, 778, 1159, -147,
    -777, 1483, -602, 1119, -1590, 644, -872, 349, 418, 329, -156, -75,
    817, 1097, 603, 610, 1322, -1285, -1465, 384, -1215, -136, 1218, -1335,
    -874, 220, -1187, -1659, -1185, -1530, -1278, 794, -1510, -854, -870, 478,
    -108, -308, 996, 991, 958, -1460, 1522, 1628,
};

__attribute__((naked, noinline, used))
static void rovari_kem_ntt_rv32(__attribute__((unused)) int16_t *r)
{
    __asm__ volatile (
        "addi sp, sp, -16\n"
        "sw s0, 0(sp)\n"
        "sw s1, 4(sp)\n"
        "sw s2, 8(sp)\n"
        "sw s3, 12(sp)\n"
        "li t6, 3329\n"
        "li t5, 62209\n"
        "addi a0, a0, 512\n"
        "la a1, rovari_kem_zetas + 2\n"
        "li a2, 256\n"
        "1:\n"
        "addi a3, a0, -512\n"
        "2:\n"
        "lh a5, 0(a1)\n"
        "addi a1, a1, 2\n"
        "mv a6, a3\n"
        "add a7, a3, a2\n"
        "mv a4, a7\n"
        "3:\n"
        "lh t0, 0(a6)\n"
        "lh t1, 0(a7)\n"
        "lh s0, 2(a6)\n"
        "lh s1, 2(a7)\n"
        "mul t1, t1, a5\n"
        "mul s1, s1, a5\n"
        "mul t2, t1, t5\n"
        "mul s2, s1, t5\n"
        "slli t2, t2, 16\n"
        "slli s2, s2, 16\n"
        "srai t2, t2, 16\n"
        "srai s2, s2, 16\n"
        "mul t2, t2, t6\n"
        "mul s2, s2, t6\n"
        "sub t1, t1, t2\n"
        "sub s1, s1, s2\n"
        "srai t1, t1, 16\n"
        "srai s1, s1, 16\n"
        "sub t3, t0, t1\n"
        "sub s3, s0, s1\n"
        "add t0, t0, t1\n"
        "add s0, s0, s1\n"
        "sh t0, 0(a6)\n"
        "sh t3, 0(a7)\n"
        "sh s0, 2(a6)\n"
        "sh s3, 2(a7)\n"
        "addi a6, a6, 4\n"
        "addi a7, a7, 4\n"
        "bne a6, a4, 3b\n"
        "mv a3, a7\n"
        "bne a3, a0, 2b\n"
        "srli a2, a2, 1\n"
        "li t0, 4\n"
        "bgeu a2, t0, 1b\n"
        "lw s0, 0(sp)\n"
        "lw s1, 4(sp)\n"
        "lw s2, 8(sp)\n"
        "lw s3, 12(sp)\n"
        "addi sp, sp, 16\n"
        "ret\n"
    );
}

__attribute__((naked, noinline, used))
static void rovari_kem_invntt_rv32(__attribute__((unused)) int16_t *r)
{
    __asm__ volatile (
        "addi sp, sp, -16\n"
        "sw s0, 0(sp)\n"
        "sw s1, 4(sp)\n"
        "sw s2, 8(sp)\n"
        "sw s3, 12(sp)\n"
        "li t6, 3329\n"
        "li t5, 62209\n"
        "li t4, 20159\n"
        "addi a0, a0, 512\n"
        "li a5, 1441\n"
        "addi a6, a0, -512\n"
        "1:\n"
        "lh t0, 0(a6)\n"
        "lh s0, 2(a6)\n"
        "mul t0, t0, a5\n"
        "mul s0, s0, a5\n"
        "mul t2, t0, t5\n"
        "mul s2, s0, t5\n"
        "slli t2, t2, 16\n"
        "slli s2, s2, 16\n"
        "srai t2, t2, 16\n"
        "srai s2, s2, 16\n"
        "mul t2, t2, t6\n"
        "mul s2, s2, t6\n"
        "sub t0, t0, t2\n"
        "sub s0, s0, s2\n"
        "srai t0, t0, 16\n"
        "srai s0, s0, 16\n"
        "sh t0, 0(a6)\n"
        "sh s0, 2(a6)\n"
        "addi a6, a6, 4\n"
        "bne a6, a0, 1b\n"
        "la a1, rovari_kem_zetas + 254\n"
        "li a2, 4\n"
        "3:\n"
        "addi a3, a0, -512\n"
        "4:\n"
        "lh a5, 0(a1)\n"
        "addi a1, a1, -2\n"
        "mv a6, a3\n"
        "add a7, a3, a2\n"
        "mv a4, a7\n"
        "5:\n"
        "lh t0, 0(a6)\n"
        "lh t1, 0(a7)\n"
        "lh s0, 2(a6)\n"
        "lh s1, 2(a7)\n"
        "add t3, t0, t1\n"
        "add s3, s0, s1\n"
        "sub t1, t1, t0\n"
        "sub s1, s1, s0\n"
        "mul t2, t3, t4\n"
        "mul s2, s3, t4\n"
        "srai t2, t2, 25\n"
        "srai s2, s2, 25\n"
        "addi t2, t2, 1\n"
        "addi s2, s2, 1\n"
        "srai t2, t2, 1\n"
        "srai s2, s2, 1\n"
        "mul t2, t2, t6\n"
        "mul s2, s2, t6\n"
        "sub t0, t3, t2\n"
        "sub s0, s3, s2\n"
        "mul t1, t1, a5\n"
        "mul s1, s1, a5\n"
        "mul t2, t1, t5\n"
        "mul s2, s1, t5\n"
        "slli t2, t2, 16\n"
        "slli s2, s2, 16\n"
        "srai t2, t2, 16\n"
        "srai s2, s2, 16\n"
        "mul t2, t2, t6\n"
        "mul s2, s2, t6\n"
        "sub t1, t1, t2\n"
        "sub s1, s1, s2\n"
        "srai t1, t1, 16\n"
        "srai s1, s1, 16\n"
        "sh t0, 0(a6)\n"
        "sh t1, 0(a7)\n"
        "sh s0, 2(a6)\n"
        "sh s1, 2(a7)\n"
        "addi a6, a6, 4\n"
        "addi a7, a7, 4\n"
        "bne a6, a4, 5b\n"
        "mv a3, a7\n"
        "bne a3, a0, 4b\n"
        "slli a2, a2, 1\n"
        "li t0, 512\n"
        "bltu a2, t0, 3b\n"
        "lw s0, 0(sp)\n"
        "lw s1, 4(sp)\n"
        "lw s2, 8(sp)\n"
        "lw s3, 12(sp)\n"
        "addi sp, sp, 16\n"
        "ret\n"
    );
}

#endif
