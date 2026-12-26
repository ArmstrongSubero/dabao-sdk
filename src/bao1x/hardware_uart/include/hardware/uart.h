/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * UART driver for the Baochip-1x, 4 instances
 * UART2 is the console on the Dabao, TX on PB14 and RX on PB13.
 */

#ifndef _HARDWARE_UART_H
#define _HARDWARE_UART_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UART_OK                    0
#define UART_ERROR_INVALID        -1
#define UART_ERROR_NULL           -2
#define UART_ERROR_SIZE           -3
#define UART_ERROR_BUSY           -4
#define UART_ERROR_TIMEOUT        -5

/* Set up a UART at 8N1. Returns the baud rate it got. */
uint32_t uart_init(uint instance, uint32_t baudrate);

/* Send a single character. Blocks until the transmit completes. */
void uart_putc(uint instance, char c);

/* Send a null-terminated string. */
void uart_puts(uint instance, const char *s);

/* Send raw bytes. Blocks until all bytes are sent. */
void uart_write(uint instance, const uint8_t *data, uint32_t len);

/* Check if a received byte is available in polling mode. */
bool uart_is_readable(uint instance);

/* Read a byte, or 0 if none came before the timeout */
char uart_getc(uint instance);

/* Get the detected peripheral clock frequency. */
uint32_t uart_get_perclk(void);

/*
 * Start a write of 1 to 256 bytes and return at once.
 * data is copied. One write per instance at a time.
 * Returns UART_OK or a UART_ERROR code.
 */
int uart_write_async(uint instance, const uint8_t *data, uint32_t len);

/* True when the last async write is off the wire */
bool uart_write_done(uint instance);

/*
 * Wait for the last async write, up to timeout_count polls.
 * Returns UART_OK, UART_ERROR_INVALID or UART_ERROR_TIMEOUT.
 */
int uart_write_wait(uint instance, uint32_t timeout_count);

/* Called when an async write finishes. Define your own to use it. */
void uart_tx_complete_hook(uint instance, int status);

#ifdef __cplusplus
}
#endif

#endif