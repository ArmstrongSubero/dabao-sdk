/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Stubs for the services in bao_mmu_services.h
 * Each one puts its number in t0 and does an ecall.
 */

#include "bao_mmu_services.h"

    .section .text.bao_mmu_stubs, "ax"
    .option push
    .option norvc

    .set bao_svc_n, 0

#define BAO_MMU_STUB(name, group, rd, wr, bytes, words) \
    .globl name;                            \
    .type name, @function;                  \
    .balign 4;                              \
name:                                       \
    li t0, bao_svc_n;                       \
    ecall;                                  \
    ret;                                    \
    .size name, . - name;                   \
    .set bao_svc_n, bao_svc_n + 1;

BAO_MMU_SERVICES(BAO_MMU_STUB)

    .globl bao_mmu_service_count
    .set bao_mmu_service_count, bao_svc_n

    .option pop
