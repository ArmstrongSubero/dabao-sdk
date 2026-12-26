/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * SPI master driver for the Baochip-1x
 * SPI2 is on the Dabao header, all on AF2
 *
 *   PC0 = SPI2_CLK
 *   PC1 = SPI2_D0/MOSI
 *   PC2 = SPI2_D1/MISO
 *   PC3 = SPI2_CS0
 */

#ifndef _HARDWARE_SPI_H
#define _HARDWARE_SPI_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set up an instance, SPI2 uses PC0 to PC2 */
void spi_init(uint instance);

/* Set the SPI mode, spi_init puts it back to 0 */
void spi_set_mode(uint instance, uint8_t cpol, uint8_t cpha);

/*
 * Write len bytes.
 * Clock is perclk / (2 * clkdiv), or perclk when clkdiv is 0.
 * clkdiv 10 is about 5 MHz.
 */
void spi_write_blocking(uint instance, const uint8_t *data, uint32_t len, uint8_t clkdiv);

/*
 * Write tx and read rx at the same time, either may be NULL.
 * Waits for a running async transfer first.
 */
void spi_write_read_blocking(uint instance, const uint8_t *tx, uint8_t *rx,
                             uint32_t len, uint8_t clkdiv);

/* SPI command builder macros (for advanced use) */
#define SPI_CMD_CFG(clkdiv, cpol, cpha) \
    ((0 << 28) | ((cpol) << 9) | ((cpha) << 8) | ((clkdiv) & 0xFF))
#define SPI_CMD_SOT(cs) \
    ((1 << 28) | ((cs) & 0x3))
#define SPI_CMD_TX_DATA(words, bitsword, lsbfirst) \
    ((6 << 28) | ((lsbfirst) << 26) | (((bitsword) - 1) << 16) | (((words) - 1) & 0xFFFF))
#define SPI_CMD_RX_DATA(words, bitsword, lsbfirst) \
    ((7 << 28) | ((lsbfirst) << 26) | (((bitsword) - 1) << 16) | (((words) - 1) & 0xFFFF))
#define SPI_CMD_FULL_DUPLEX(words, bitsword, lsbfirst) \
    ((0xC << 28) | ((lsbfirst) << 26) | (((bitsword) - 1) << 16) | (((words) - 1) & 0xFFFF))
/* Bit 0 raises an event, bit 1 keeps CS asserted (udma_spim_ctrl.sv). */
#define SPI_CMD_EOT(evt, cs_keep) \
    ((9 << 28) | (((cs_keep) & 1) << 1) | ((evt) & 1))

/*
 * Start a transfer and return at once, one at a time.
 * tx NULL sends zeros, rx_len 0 only writes.
 * See spi_async_done() and spi_async_read().
 */
void spi_write_read_async(uint instance, const uint8_t *tx, uint32_t len,
                          uint8_t clkdiv);

/* Returns true when the last async transfer has completed. */
bool spi_async_done(uint instance);

/* Block until the last async transfer completes. */
void spi_async_wait(uint instance);

/* Copy received data from the internal RX buffer after async transfer. */
void spi_async_read(uint instance, uint8_t *rx, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif
