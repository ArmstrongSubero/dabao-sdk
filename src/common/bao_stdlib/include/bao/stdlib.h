/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Delays, printf and system init
 */

#ifndef _BAO_STDLIB_H
#define _BAO_STDLIB_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Millisecond delay using the hardware tick timer. */
void delay_ms(uint32_t ms);

/* Wait us microseconds. The first call takes about 5 ms more to calibrate. */
void delay_us(uint32_t us);

/* Cycles per microsecond, measured on the first call in about 5 ms */
uint32_t cycles_per_us(void);

/* Get milliseconds since boot (from tick timer). */
uint64_t millis(void);

/* Small printf on UART2 with %d, %u, %x, %s, %c, %% and widths like %04x */
void mini_printf(const char *fmt, ...);

/* RTOS hooks, weak in delay.c and stdio.c, replaced by a kernel port */
int bao_rtos_delay_ms(uint32_t ms);
void bao_rtos_stdio_lock(void);
void bao_rtos_stdio_unlock(void);

/*
 * Call this first in main().
 * Clears pending events, sets up UART2 at 115200 and starts the tick timer.
 */
void bao_init(void);

/* Clear all pending events and turn every source off, called by bao_init */
void bao_events_clear(void);

/* Set up UART2 for printf output. Called by bao_init(). */
void setup_default_uart(void);

#ifdef __cplusplus
}
#endif

#endif
