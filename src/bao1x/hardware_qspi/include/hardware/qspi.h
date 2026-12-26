/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * QSPI driver for the Baochip-1x UDMA SPI master
 *
 *   PC11 = QSPI1_CLK
 *   PC7  = QSPI1_D0
 *   PC8  = QSPI1_D1
 *   PC9  = QSPI1_D2
 *   PC10 = QSPI1_D3
 *   PC12 = QSPI1_CS0
 *
 * PC13 (CS1) is left alone. It is the PROG button on the Dabao, and a
 * persistent board needs it to get back to boot1.
 *
 *   qspi_init(1, 10);                      // about 5 MHz
 *   qspi_select(1, 0);
 *   qspi_send_cmd(1, 0x9F);                // JEDEC ID
 *   qspi_read_blocking(1, buf, 3, false);
 *   qspi_deselect(1);
 */

#ifndef _HARDWARE_QSPI_H
#define _HARDWARE_QSPI_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Set up a SPIM instance, instance 1 uses PC7 to PC12.
 * Clock is perclk / (2 * clkdiv), or perclk when clkdiv is 0.
 * clkdiv 10 is about 5 MHz.
 */
void qspi_init(uint instance, uint8_t clkdiv);

/* Assert chip select. Use 0, CS1 is not connected on the Dabao. */
void qspi_select(uint instance, uint8_t cs);

/* Release chip select */
void qspi_deselect(uint instance);

/* Send a command byte on D0 */
void qspi_send_cmd(uint instance, uint8_t cmd);

/* Send a command byte on all 4 lines, for QPI mode */
void qspi_send_cmd_quad(uint instance, uint8_t cmd);

/* Send 1 to 31 dummy clocks */
void qspi_dummy(uint instance, uint8_t cycles);

/* Send bytes on one line, or four with quad */
void qspi_write_blocking(uint instance, const uint8_t *data,
                          uint32_t len, bool quad);

/* Read bytes on one line, or four with quad */
void qspi_read_blocking(uint instance, uint8_t *data,
                         uint32_t len, bool quad);

/* Run a raw UDMA command list, up to 16 words */
void qspi_exec_cmds(uint instance, const uint32_t *cmds, uint32_t ncmds);

/* True while the interface is busy */
bool qspi_busy(uint instance);

/* Wait until the interface is idle */
void qspi_wait(uint instance);

/* True if a transfer gave up waiting, stays set until cleared */
bool qspi_timed_out(uint instance);

/* Clear the timeout flag */
void qspi_clear_timeout(uint instance);

/* - */
/* UDMA SPI command builder macros                                     */
/*                                                                     */
/* These cover the full command set from the RTL, including SEND_CMD    */
/* and DUMMY which the standard SPI driver does not expose.             */
/* - */

/* Configure clock divider, polarity, phase */
#define QSPI_CMD_CFG(clkdiv, cpol, cpha) \
    ((0x0 << 28) | ((cpol) << 9) | ((cpha) << 8) | ((clkdiv) & 0xFF))

/* Assert chip select */
#define QSPI_CMD_SOT(cs) \
    ((0x1 << 28) | ((cs) & 0x3))

/* Send command/instruction byte (bit 27 = quad flag) */
#define QSPI_CMD_SEND_CMD(quad, nbits, value) \
    ((0x2 << 28) | (((quad) ? 1 : 0) << 27) | ((((nbits) - 1) & 0x1F) << 16) | ((value) & 0xFFFF))

/* Insert dummy clock cycles */
#define QSPI_CMD_DUMMY(cycles) \
    ((0x4 << 28) | ((((cycles) - 1) & 0x1F) << 16))

/* Transmit data (bit 27 = quad flag) */
#define QSPI_CMD_TX_DATA(words, bitsword, quad, lsbfirst) \
    ((0x6 << 28) | (((quad) ? 1 : 0) << 27) | ((lsbfirst) << 26) \
     | (((bitsword) - 1) << 16) | (((words) - 1) & 0xFFFF))

/* Receive data (bit 27 = quad flag) */
#define QSPI_CMD_RX_DATA(words, bitsword, quad, lsbfirst) \
    ((0x7 << 28) | (((quad) ? 1 : 0) << 27) | ((lsbfirst) << 26) \
     | (((bitsword) - 1) << 16) | (((words) - 1) & 0xFFFF))

/* End transfer, deassert CS */
/* Bit 0 raises an event, bit 1 keeps CS asserted (udma_spim_ctrl.sv). */
#define QSPI_CMD_EOT(evt, cs_keep) \
    ((0x9 << 28) | (((cs_keep) & 1) << 1) | ((evt) & 1))

/* Full duplex (always single-line, bit 27 is unused) */
#define QSPI_CMD_FULL_DUPLEX(words, bitsword, lsbfirst) \
    ((0xC << 28) | ((lsbfirst) << 26) \
     | (((bitsword) - 1) << 16) | (((words) - 1) & 0xFFFF))

/* Repeat next command N times */
#define QSPI_CMD_RPT(count) \
    ((0x8 << 28) | ((count) & 0xFFFF))

/* End repeat */
#define QSPI_CMD_RPT_END \
    (0xA << 28)

#ifdef __cplusplus
}
#endif

#endif