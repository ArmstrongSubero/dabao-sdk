/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Long I2C transfers against an MPU6050
 *
 * Wiring
 *   PB11 --> SCL
 *   PB12 --> SDA
 *   GND  --> AD0
 *   PB14 --> USB serial RX
 */

#include "bao.h"
#include "hardware/i2c.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/udma.h"

#define MPU_ADDR       0x68
#define MPU_USER_CTRL  0x6A
#define MPU_PWR_MGMT   0x6B
#define MPU_FIFO_COUNT 0x72
#define MPU_FIFO_RW    0x74
#define MPU_WHO_AM_I   0x75

static uint8_t tx[1024];
static uint8_t rx[1100];
static uint32_t stuck[4] __attribute__((section(".dma_buffers")));

static int tests;
static int failed;

static void result(const char *name, uint32_t len, int rc, bool ok)
{
    tests++;
    if (!ok)
        failed++;

    mini_printf("%s %d bytes, rc %d %s\r\n", name, (int)len, rc, ok ? "PASS" : "FAIL");
}

static int set_reg(uint8_t reg, uint8_t value)
{
    uint8_t msg[2] = { reg, value };

    return i2c_write_blocking(0, MPU_ADDR, msg, 2);
}

// Read len bytes starting at WHO_AM_I
static void test_read(uint32_t len)
{
    uint8_t reg = MPU_WHO_AM_I;
    int rc = i2c_write_read_blocking(0, MPU_ADDR, &reg, 1, rx, len);

    result("read ", len, rc, rc == I2C_OK && rx[0] == 0x68);
}

// Write len bytes in one transfer, the register then len - 1 bytes of data
static void test_write(uint32_t len)
{
    uint32_t data = len - 1;
    uint8_t reg = MPU_FIFO_COUNT;
    uint8_t count[2] = { 0, 0 };
    bool ok;
    int rc;

    // Empty the FIFO
    set_reg(MPU_USER_CTRL, 0x00);
    set_reg(MPU_USER_CTRL, 0x04);
    set_reg(MPU_USER_CTRL, 0x40);

    tx[0] = MPU_FIFO_RW;
    for (uint32_t i = 0; i < data; i++)
        tx[i + 1] = (uint8_t)(i * 7 + len);

    rc = i2c_write_blocking(0, MPU_ADDR, tx, len);
    ok = rc == I2C_OK;

    i2c_write_read_blocking(0, MPU_ADDR, &reg, 1, count, 2);
    ok = ok && (uint32_t)((count[0] << 8) | count[1]) == data;

    // Read the data back
    reg = MPU_FIFO_RW;
    if (ok)
        ok = i2c_write_read_blocking(0, MPU_ADDR, &reg, 1, rx, data) == I2C_OK;

    for (uint32_t i = 0; ok && i < data; i++)
        ok = rx[i] == tx[i + 1];

    result("write", len, rc, ok);
}

// Start a write with no data behind it, so it never ends, then carry on
static void test_stuck(void)
{
    uint8_t reg = MPU_WHO_AM_I;
    bool ok;
    int first;
    int second;

    stuck[0] = I2C_CMD_START;
    stuck[1] = I2C_CMD_WRB(MPU_ADDR << 1);
    stuck[2] = I2C_CMD_WR;
    stuck[3] = I2C_CMD_STOP;
    memory_fence();

    REG32(UDMA_I2C0_BASE + UDMA_CMD_SADDR_OFFSET) = (uint32_t)(uintptr_t)stuck;
    REG32(UDMA_I2C0_BASE + UDMA_CMD_SIZE_OFFSET) = sizeof(stuck);
    REG32(UDMA_I2C0_BASE + UDMA_CMD_CFG_OFFSET) = UDMA_CFG_EN | UDMA_CFG_SIZE_32;
    memory_fence();

    first = i2c_write_read_blocking(0, MPU_ADDR, &reg, 1, rx, 1);
    rx[0] = 0;
    second = i2c_write_read_blocking(0, MPU_ADDR, &reg, 1, rx, 1);
    ok = second == I2C_OK && rx[0] == 0x68;

    tests++;
    if (!ok)
        failed++;

    mini_printf("stuck bus, rc %d then %d %s\r\n", first, second, ok ? "PASS" : "FAIL");
}

int main(void)
{
    static const uint16_t reads[] = { 1, 2, 255, 256, 257, 258, 512, 513, 1025 };
    static const uint16_t writes[] = { 2, 255, 256, 257, 511, 512, 513, 768 };

    bao_init();
    mini_printf("\r\ni2c_lengths\r\n");

    i2c_init(0, 400000);
    delay_ms(100);

    if (set_reg(MPU_PWR_MGMT, 0x00) != I2C_OK) {
        mini_printf("MPU6050 did not answer at 0x68, check the wiring\r\n");
        return 0;
    }

    delay_ms(100);

    for (uint32_t i = 0; i < sizeof(reads) / sizeof(reads[0]); i++)
        test_read(reads[i]);

    for (uint32_t i = 0; i < sizeof(writes) / sizeof(writes[0]); i++)
        test_write(writes[i]);

    test_stuck();

    mini_printf("%d tests, %d failed\r\n", tests, failed);
    return 0;
}
