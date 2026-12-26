/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * I2C master driver for the Baochip-1x
 * I2C0 is on the Dabao header, SCL on PB11 and SDA on PB12.
 */

#ifndef _HARDWARE_I2C_H
#define _HARDWARE_I2C_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set up an instance, I2C0 uses PB11 and PB12 */
void i2c_init(uint instance, uint32_t speed_hz);

/* Write len bytes. Returns 0 on success. */
int i2c_write_blocking(uint instance, uint8_t addr,
                       const uint8_t *data, uint32_t len);

/* Read len bytes. Returns 0 on success. */
int i2c_read_blocking(uint instance, uint8_t addr,
                      uint8_t *data, uint32_t len);

/* Write then read with a repeated start */
int i2c_write_read_blocking(uint instance, uint8_t addr,
                            const uint8_t *src, uint32_t src_len,
                            uint8_t *dst, uint32_t dst_len);

/*
 * Start a write then read and return at once.
 * One transfer at a time. See i2c_async_done() and i2c_async_read().
 */
void i2c_write_read_async(uint instance, uint8_t addr,
                          const uint8_t *src, uint32_t src_len,
                          uint32_t rx_len);

/* Returns true when the last async transfer has completed. */
bool i2c_async_done(uint instance);

/* Block until the last async transfer completes. */
void i2c_async_wait(uint instance);

/* Copy received data from internal RX buffer after async transfer. */
void i2c_async_read(uint instance, uint8_t *dst, uint32_t len);

/*
 * I2C_OK when done, I2C_ERR_NACK if nothing answered, I2C_ERR_TIMEOUT
 * while busy. A NACK leaves 0xFF in the buffer, so check this first.
 */
int i2c_async_status(uint instance);

/* I2C command opcodes (for building custom sequences) */
/* Most bytes in one transfer */
#define I2C_MAX_XFER        4096

/* Return codes for the blocking transfer functions. */
#define I2C_OK               0
#define I2C_ERR_LEN        (-1)   /* length exceeds I2C_MAX_XFER */
#define I2C_ERR_TIMEOUT    (-2)   /* never finished, bus was reset */
#define I2C_ERR_NACK       (-3)   /* slave did not acknowledge     */
#define I2C_ERR_INVALID    (-4)   /* instance out of range         */

#define I2C_CMD_SHIFT       28
#define I2C_CMD_CFG_ID      0x0E
#define I2C_CMD_START_ID    0x00
#define I2C_CMD_STOP_ID     0x02
#define I2C_CMD_RD_ACK_ID   0x04
#define I2C_CMD_RD_NACK_ID  0x06
#define I2C_CMD_WR_ID       0x08
#define I2C_CMD_WRB_ID      0x07
#define I2C_CMD_RPT_ID      0x0C
#define I2C_CMD_EOT_ID      0x09

#define I2C_CMD_CFG(div)    ((I2C_CMD_CFG_ID << I2C_CMD_SHIFT) | ((div) & 0xFFFF))
#define I2C_CMD_START       (I2C_CMD_START_ID << I2C_CMD_SHIFT)
#define I2C_CMD_STOP        (I2C_CMD_STOP_ID << I2C_CMD_SHIFT)
#define I2C_CMD_RDACK       (I2C_CMD_RD_ACK_ID << I2C_CMD_SHIFT)
#define I2C_CMD_RDNACK      (I2C_CMD_RD_NACK_ID << I2C_CMD_SHIFT)
#define I2C_CMD_WR          (I2C_CMD_WR_ID << I2C_CMD_SHIFT)
#define I2C_CMD_WRB(b)      ((I2C_CMD_WRB_ID << I2C_CMD_SHIFT) | ((b) & 0xFF))
#define I2C_CMD_REPEAT(n)   ((I2C_CMD_RPT_ID << I2C_CMD_SHIFT) | ((n) & 0xFFFF))

#ifdef __cplusplus
}
#endif

#endif