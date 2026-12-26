/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * CGU and PMU register addresses
 * Use them through BAO_DRIVER_READ32 and BAO_DRIVER_WRITE32 only, see
 * bao/bao_forbidden.h.
 */

#ifndef _HARDWARE_REGS_PMU_H
#define _HARDWARE_REGS_PMU_H

#include "hardware/regs/addressmap.h"

/* CGU registers */
#define CGU_LP              (CGU_BASE + 0x04)
#define CGU_SEL0            (CGU_BASE + 0x10)
#define CGU_FD_FCLK         (CGU_BASE + 0x14)
#define CGU_FD_ACLK         (CGU_BASE + 0x18)
#define CGU_SET             (CGU_BASE + 0x2C)
#define CGU_SEL1            (CGU_BASE + 0x30)

/* PMU registers (in the AON domain) */
#define PMU_WKUPMASK        (AON_BASE + 0x08)
#define PMU_CR              (AON_BASE + 0x10)
#define PMU_CRPD            (AON_BASE + 0x18)
#define PMU_PDAR            (AON_BASE + 0x44)
#define PMU_SR              (AON_BASE + 0x38)

/* RTC registers */
#define RTC_DR              (RTC_BASE + 0x00)
#define RTC_MR              (RTC_BASE + 0x04)
#define RTC_LR              (RTC_BASE + 0x08)
#define RTC_CR              (RTC_BASE + 0x0C)
#define RTC_IMSC            (RTC_BASE + 0x10)
#define RTC_RIS             (RTC_BASE + 0x14)
#define RTC_ICR             (RTC_BASE + 0x1C)

/* AON clock registers */
#define AON_CLK32K_SEL      (AON_BASE + 0x00)
#define AON_CLK1HZ_FD       (AON_BASE + 0x04)

/* WDT registers */
#define WDT_VAL             (WDT_BASE + 0x00)
#define WDT_CNT             (WDT_BASE + 0x04)
#define WDT_CFG             (WDT_BASE + 0x08)
#define WDT_CLR             (WDT_BASE + 0x0C)
#define WDT_INTRAW          (WDT_BASE + 0x10)
#define WDT_INT             (WDT_BASE + 0x14)
#define WDT_LOCKCR          0x40041C00UL

/* WDT constants */
#define WDT_UNLOCK_KEY      0x1ACCE551UL
#define WDT_LOCK_KEY        0x00000000UL
#define WDT_FEED_VALUE      0x5AUL
#define WDT_CFG_IRQ_EN      (1 << 0)
#define WDT_CFG_RESET_EN    (1 << 1)

/* ReRAM controller, written by rram.c only */
#define RRC_CR              REG32(RRC_BASE + 0x00)

#endif
