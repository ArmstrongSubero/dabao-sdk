/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * W25Q NOR flash driver on QSPI, for the W25Q64, W25Q128 and similar
 *
 *   w25q_init(1, 0, 10);     // SPIM1, CS0, clkdiv 10
 *   w25q_read_id(&mfr, &dev);
 *   w25q_read(0x000000, buf, 256);
 *   w25q_erase_sector(0x010000);
 *   w25q_write(0x010000, data, 128);
 */

#ifndef _HARDWARE_W25Q_H
#define _HARDWARE_W25Q_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Flash geometry (W25Q128FV defaults) */
#define W25Q_PAGE_SIZE          256
#define W25Q_SECTOR_SIZE        4096        /* 4 KB sector erase */
#define W25Q_BLOCK_SIZE_32K     0x8000      /* 32 KB block erase */
#define W25Q_BLOCK_SIZE_64K     0x10000     /* 64 KB block erase */

/* Status register bits */
#define W25Q_SR1_BUSY           0x01
#define W25Q_SR1_WEL            0x02
#define W25Q_SR2_QE             0x02        /* Quad Enable in SR2 */

/*
 * Set up QSPI, reset the flash and check its ID.
 * Use instance 1 and cs 0 on the Dabao.
 * Returns 0, or negative on failure.
 */
int w25q_init(uint instance, uint8_t cs, uint8_t clkdiv);

/* Read the IDs, mfr is 0xEF for Winbond */
void w25q_read_id(uint8_t *mfr, uint8_t *dev);

/* Read the 3 byte JEDEC ID */
void w25q_read_jedec_id(uint8_t *id);

/* Read len bytes from a 24 bit address */
void w25q_read(uint32_t addr, uint8_t *buf, uint32_t len);

/*
 * Write len bytes to an erased region, any length.
 * Returns 0, or negative on failure.
 */
int w25q_write(uint32_t addr, const uint8_t *data, uint32_t len);

/* Erase the 4 KB sector at addr. Returns 0, or negative on failure. */
int w25q_erase_sector(uint32_t addr);

/* Erase the 64 KB block at addr. Returns 0, or negative on failure. */
int w25q_erase_block(uint32_t addr);

/*
 * Erase the whole chip, up to 200 seconds on a W25Q128.
 * Returns 0, or negative on failure.
 */
int w25q_erase_chip(void);

/* Read status register 1 */
uint8_t w25q_read_sr1(void);

/* Read status register 2 */
uint8_t w25q_read_sr2(void);


/*
 * Quad mode, not supported yet, returns BAO_ERROR.
 * Quad reads go bad after about 13 bytes on the Dabao.
 */
int w25q_enable_quad(void);

/* True while a write or erase is running */
bool w25q_is_busy(void);

/* Wait until the flash is ready, 210 s at most */
void w25q_wait_busy(void);

/* True if w25q_wait_busy() gave up */
bool w25q_timed_out(void);

/* Clear the timeout flag */
void w25q_clear_timeout(void);

#ifdef __cplusplus
}
#endif

#endif
