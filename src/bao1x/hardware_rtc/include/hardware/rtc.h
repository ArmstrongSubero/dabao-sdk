/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * RTC driver for the Baochip-1x, 32 bit seconds counter
 * The Dabao has no 32 kHz crystal, so calibrate the divider against the
 * TickTimer to get 1 Hz.
 */

#ifndef _HARDWARE_RTC_H
#define _HARDWARE_RTC_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Stop the RTC. The divider boot1 set is left in place. */
void rtc_init(void);

/*
 * Set the divider, 14 bits. Tick rate is clk32k / (2 * (div + 1)).
 * Do not calibrate from div 0.
 */
void rtc_set_divider(uint32_t div);

/* Start the RTC counter. */
void rtc_start(void);

/* Stop the RTC counter. */
void rtc_stop(void);

/* Set the RTC counter value (seconds since epoch). */
void rtc_set_time(uint32_t seconds);

/* Read the current RTC counter value. */
uint32_t rtc_get_time(void);

/* Set the match value. The alarm flag sets when the counter reaches it. */
void rtc_set_alarm(uint32_t seconds);

/* True once the counter has reached the match value. */
bool rtc_alarm_fired(void);

/* Clear the alarm flag. */
void rtc_clear_alarm(void);

/* Let the alarm wake the chip from power down */
void rtc_alarm_wake(bool enable);

#ifdef __cplusplus
}
#endif

#endif
