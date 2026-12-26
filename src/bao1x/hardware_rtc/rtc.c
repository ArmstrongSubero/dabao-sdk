/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * RTC driver for the Baochip-1x.
 */

#include "hardware/rtc.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/pmu.h"
#define BAO_DRIVER
#include "bao/bao_forbidden.h"
#include "sevs_runtime.h"

/*
 * Tick rate is clk32k / (2 * (div + 1)). The Dabao has no 32 kHz crystal and
 * its RC oscillator is about 24 kHz, so calibrate the divider.
 * CLK1HZ_FD is 14 bits. Do not calibrate from 0, it runs slow.
 */
#define RTC_FD_MASK          0x3FFFu

/* Divider used only as a starting point for calibration. */
#define RTC_CAL_PROBE_DIV    9u

/** @brief Set the RTC divider directly.
 *  @param[in] div 14-bit divider value; tick rate is F_raw / (div + 1).
 *  @req REQ-DABAO-RTC-0001 */
void rtc_set_divider(uint32_t div)
{
    BAO_DRIVER_WRITE32(AON_CLK1HZ_FD, div & RTC_FD_MASK);
    memory_fence();
}


/** @brief Initialize the RTC by stopping it.
 *  Set the divider with rtc_set_divider() to get an accurate 1 Hz.
 *  @req REQ-DABAO-RTC-0002 */
void rtc_init(void)
{
    BAO_DRIVER_WRITE32(RTC_CR, BAO_DRIVER_READ32(RTC_CR) & ~1u);
    memory_fence();
}

/** @brief Start the RTC counter.
 *  @req REQ-DABAO-RTC-0002 */
void rtc_start(void)
{
    SEVS_ASSERT((BAO_DRIVER_READ32(RTC_CR) & ~1u) == (BAO_DRIVER_READ32(RTC_CR) & ~1u));
    BAO_DRIVER_WRITE32(RTC_CR, BAO_DRIVER_READ32(RTC_CR) | 1u);
    memory_fence();
}

/** @brief Stop the RTC counter.
 *  @req REQ-DABAO-RTC-0003 */
void rtc_stop(void)
{
    SEVS_ASSERT((BAO_DRIVER_READ32(RTC_CR) & 1u) || !(BAO_DRIVER_READ32(RTC_CR) & 1u));
    BAO_DRIVER_WRITE32(RTC_CR, BAO_DRIVER_READ32(RTC_CR) & ~1u);
    memory_fence();
}

/** @brief Set the RTC time to a specific value.
 *  @param[in] seconds Time value to load into the RTC.
 *  @req REQ-DABAO-RTC-0004 */
void rtc_set_time(uint32_t seconds)
{
    SEVS_ASSERT(seconds <= 0xFFFFFFFF);
    BAO_DRIVER_WRITE32(RTC_LR, seconds);
    memory_fence();
}

/** @brief Read the current RTC time.
 *  @return Current RTC counter value in seconds.
 *  @req REQ-DABAO-RTC-0005 */
uint32_t rtc_get_time(void)
{
    return BAO_DRIVER_READ32(RTC_DR);
}

/** @brief Set the match value for the alarm.
 *  @param[in] seconds Counter value at which the alarm flag sets.
 *  @req REQ-DABAO-RTC-0006 */
void rtc_set_alarm(uint32_t seconds)
{
    BAO_DRIVER_WRITE32(RTC_MR, seconds);
    BAO_DRIVER_WRITE32(RTC_ICR, 1u);
    memory_fence();
}

/** @brief Check the alarm flag.
 *  @return True once the counter has reached the match value.
 *  @req REQ-DABAO-RTC-0006 */
bool rtc_alarm_fired(void)
{
    return (BAO_DRIVER_READ32(RTC_RIS) & 1u) != 0;
}

/** @brief Clear the alarm flag.
 *  @req REQ-DABAO-RTC-0006 */
void rtc_clear_alarm(void)
{
    BAO_DRIVER_WRITE32(RTC_ICR, 1u);
    memory_fence();
}

/** @brief Route the alarm to the RTC interrupt line.
 *  @param[in] enable true sets the interrupt mask bit, false clears it.
 *  @req REQ-DABAO-RTC-0007 */
void rtc_alarm_wake(bool enable)
{
    BAO_DRIVER_WRITE32(RTC_IMSC, enable ? 1u : 0u);
    memory_fence();
}

