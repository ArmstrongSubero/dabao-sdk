/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power down driver for the Baochip-1x.
 */

#include "hardware/power.h"
#include "hardware/rtc.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/pmu.h"
#include "hardware/regs/timer.h"
#define BAO_DRIVER
#include "bao/bao_forbidden.h"
#include "sevs_runtime.h"

/*
 * Mask every wake source not asked for. PF1 reads low on the Dabao and
 * would cancel power down at once. Do not select the 32 kHz clock, the
 * board has no crystal for it.
 * PMUCRPD 0x0C turns off the internal regulators, same as Xous deep_sleep.
 */
#define PMU_WAKE_ALL        0x3FFu
#define PMU_CRPD_OFF        0x0Cu
#define PMU_PDAR_KEY        0x5Au
#define POWER_DOWN_WAIT_MS  20u

/** @brief Enter power down until a wake source rises.
 *  @param[in] wake_sources POWER_WAKE_* bits.
 *  @return false if no source was given or power down did not happen.
 *  @req REQ-DABAO-PWR-0001 */
bool power_down(uint32_t wake_sources)
{
    wake_sources &= POWER_WAKE_RTC;
    SEVS_ASSERT((wake_sources & ~PMU_WAKE_ALL) == 0u);
    if (wake_sources == 0u) {
        return false;
    }

    if (wake_sources & POWER_WAKE_RTC) {
        rtc_alarm_wake(true);
    }

    BAO_DRIVER_WRITE32(PMU_WKUPMASK, (PMU_WAKE_ALL & ~wake_sources) << 8);
    BAO_DRIVER_WRITE32(PMU_CRPD, PMU_CRPD_OFF);
    memory_fence();
    BAO_DRIVER_WRITE32(PMU_PDAR, PMU_PDAR_KEY);
    memory_fence();

    uint32_t t0 = TICKTIMER_TIME0;
    while ((uint32_t)(TICKTIMER_TIME0 - t0) < POWER_DOWN_WAIT_MS) {
    }
    return false;
}
