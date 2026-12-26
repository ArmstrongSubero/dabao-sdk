/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _BAO_PLATFORM_H
#define _BAO_PLATFORM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "hardware/regs/addressmap.h"

typedef unsigned int uint;

#define REG32(addr)     (*(volatile uint32_t *)(uintptr_t)(addr))

/* Privilege level of SDK code, supervisor with BAO_MMU and machine without */
#ifdef BAO_MMU
#define BAO_CSR_STATUS      "sstatus"
#define BAO_CSR_IE          "sie"
#define BAO_CSR_CAUSE       "scause"
#define BAO_CSR_XIM         "0x9C0"
#define BAO_CSR_XIP         "0xDC0"
#define BAO_CSR_CYCLE       "cycle"
#define BAO_CSR_CYCLEH      "cycleh"
#define BAO_STATUS_IE_IMM   "0x2"
#define BAO_STATUS_IE       0x2u
#define BAO_EXT_IE_BIT      9
#define BAO_CAUSE_EXT_IRQ   0x80000009u
#else
#define BAO_CSR_STATUS      "mstatus"
#define BAO_CSR_IE          "mie"
#define BAO_CSR_CAUSE       "mcause"
#define BAO_CSR_XIM         "0xBC0"
#define BAO_CSR_XIP         "0xFC0"
#define BAO_CSR_CYCLE       "mcycle"
#define BAO_CSR_CYCLEH      "mcycleh"
#define BAO_STATUS_IE_IMM   "0x8"
#define BAO_STATUS_IE       0x8u
#define BAO_EXT_IE_BIT      11
#define BAO_CAUSE_EXT_IRQ   0x8000000Bu
#endif

static inline void memory_fence(void)
{
    __asm__ volatile ("fence" ::: "memory");
}

/*
 * Critical sections, these nest.
 * RRAM writes need them, an interrupt in the middle sends the page to the
 * wrong address.
 *
 *     uint32_t s = critical_enter();
 *     ...
 *     critical_exit(s);
 */
static inline uint32_t critical_enter(void)
{
    uint32_t state;
    __asm__ volatile ("csrrci %0, " BAO_CSR_STATUS ", " BAO_STATUS_IE_IMM
                      : "=r" (state) :: "memory");
    return state;
}

/* Puts back the interrupt enable only */
static inline void critical_exit(uint32_t state)
{
    __asm__ volatile ("csrs " BAO_CSR_STATUS ", %0"
                      :: "r" (state & BAO_STATUS_IE) : "memory");
}

#define BAO_OK              0
#define BAO_ERROR           (-1)
#define BAO_ERROR_TIMEOUT   (-2)

#endif