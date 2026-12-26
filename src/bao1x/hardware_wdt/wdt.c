/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Watchdog timer driver for the Baochip-1x.
 */

#include "hardware/wdt.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/pmu.h"
#define BAO_DRIVER
#include "bao/bao_forbidden.h"
#include "sevs_runtime.h"

/* The WDT runs from PCLK, ACLK / 8 is 43.75 MHz */
#define WDT_CLK_HZ     (ACLK_HZ / 8)

/* Longest timeout the 32 bit counter can hold */
#define WDT_MAX_TIMEOUT_MS  98000u

/**
 * @brief Start the watchdog timer.
 *
 * Missing the deadline once raises an interrupt, twice resets the chip, so
 * the reset comes at 2 * timeout_ms after the last feed.
 * @param[in] timeout_ms Feed deadline in milliseconds (must be > 0).
 * @req REQ-DABAO-WDT-0001
 */
void wdt_start(uint32_t timeout_ms)
{
    SEVS_ASSERT(timeout_ms > 0);

    /* Clamp first or the multiply overflows */
    if (timeout_ms > WDT_MAX_TIMEOUT_MS) {
        timeout_ms = WDT_MAX_TIMEOUT_MS;
    }

    uint32_t load_value = (WDT_CLK_HZ / 1000u) * timeout_ms;
    if (load_value == 0) {
        load_value = 1;
    }
    wdt_start_raw(load_value);
}

/** @brief Start the watchdog timer with a raw counter value.
 *  @param[in] load_value Raw counter load value (must be > 0).
 *  @req REQ-DABAO-WDT-0002 */
void wdt_start_raw(uint32_t load_value)
{
    SEVS_ASSERT(load_value > 0);
    BAO_DRIVER_WRITE32(WDT_LOCKCR, WDT_UNLOCK_KEY);
    memory_fence();

    BAO_DRIVER_WRITE32(WDT_VAL, load_value);
    BAO_DRIVER_WRITE32(WDT_CFG, WDT_CFG_IRQ_EN | WDT_CFG_RESET_EN);
    memory_fence();

    BAO_DRIVER_WRITE32(WDT_LOCKCR, WDT_LOCK_KEY);
    memory_fence();
}

/** @brief Feed (reset) the watchdog timer.
 *  @req REQ-DABAO-WDT-0003 */
void wdt_feed(void)
{
    BAO_DRIVER_WRITE32(WDT_LOCKCR, WDT_UNLOCK_KEY);
    memory_fence();
    BAO_DRIVER_WRITE32(WDT_CLR, WDT_FEED_VALUE);
    BAO_DRIVER_WRITE32(WDT_LOCKCR, WDT_LOCK_KEY);
    memory_fence();
}

/** @brief Read the current watchdog counter value.
 *  @return Current WDT countdown value.
 *  @req REQ-DABAO-WDT-0004 */
uint32_t wdt_get_count(void)
{
    return BAO_DRIVER_READ32(WDT_CNT);
}