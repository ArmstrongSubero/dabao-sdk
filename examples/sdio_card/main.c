/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * SD card on the UDMA SDIO host, 1 bit mode
 * SDIO_WRITE_TEST overwrites blocks 100, 101, 200 and 201. Off by default.
 *
 * Wiring
 *   PC0 --> CLK
 *   PC1 --> CMD
 *   PC2 --> DAT0
 *   10k pull ups on CMD and DAT0 to DAT3
 */

#include "bao.h"
#include "hardware/gpio.h"

#define SDIO_WRITE_TEST 0

#define UDMA   0x50100000u
#define SDIO   0x5010D000u
#define TXBUF  0x50020000u
#define RXBUF  0x50021000u

#define R_RX_SADDR 0x00
#define R_RX_SIZE  0x04
#define R_RX_CFG   0x08
#define R_TX_SADDR 0x10
#define R_TX_SIZE  0x14
#define R_TX_CFG   0x18
#define R_CMD_OP   0x20
#define R_CMD_ARG  0x24
#define R_SETUP    0x28
#define R_START    0x2C
#define R_RSP0     0x30
#define R_CLKDIV   0x40
#define R_STATUS   0x44
#define R_TIMEOUT  0x48

#define RSP_NONE   0
#define RSP_48     1
#define RSP_48NC   2
#define RSP_136    3
#define RSP_48B    4

#define SETUP_EN    0x1
#define SETUP_READ  0x2

#define DIV_INIT   250
#define DIV_DATA   10

static uint32_t rd(uint32_t off)
{
    return REG32(SDIO + off);
}

static void wr(uint32_t off, uint32_t v)
{
    REG32(SDIO + off) = v;
}

static uint32_t cmd(uint32_t op, uint32_t arg, uint32_t type, uint32_t stopopt)
{
    uint32_t st;
    uint32_t spins = 0;

    wr(R_STATUS, 3);
    wr(R_CMD_OP, (stopopt << 16) | (op << 8) | type);
    wr(R_CMD_ARG, arg);
    wr(R_START, 1);

    do {
        st = rd(R_STATUS);
    } while (!(st & 3) && ++spins < 2000000);

    if (spins >= 2000000)
        return 0xFFFFFFFFu;
    return st;
}

static void show(const char *name, uint32_t st)
{
    mini_printf("%s: STATUS 0x%08x eot %d err %d cmd status %x data status %x RSP0 0x%08x\r\n",
                name,
                st,
                (int)(st & 1),
                (int)((st >> 1) & 1),
                (int)((st >> 16) & 0x3F),
                (int)((st >> 24) & 0x3F),
                rd(R_RSP0));
}

static void data_idle(void)
{
    uint32_t spins = 0;

    while (((rd(R_TIMEOUT) >> 20) & 0x1F) && ++spins < 4000000)
        ;
}

static uint32_t read_blocks(uint32_t lba, uint32_t n)
{
    uint32_t i;
    uint32_t st;

    for (i = 0; i < 128 * n; i++)
        REG32(RXBUF + 4 * i) = 0;

    wr(R_RX_SADDR, RXBUF);
    wr(R_RX_SIZE, 512 * n);
    wr(R_RX_CFG, 0x10);
    wr(R_SETUP, (511u << 16) | ((n - 1) << 8) | SETUP_READ | SETUP_EN);

    st = cmd(n > 1 ? 18 : 17, lba, RSP_48, n > 1 ? 3 : 2);
    data_idle();
    st = rd(R_STATUS);
    wr(R_SETUP, 0);
    return st;
}

#if SDIO_WRITE_TEST
static uint32_t pattern(uint32_t lba, uint32_t i)
{
    return (lba * 0x01000193u) ^ (i * 0x9E3779B9u) ^ 0x5A5AA5A5u;
}

static int compare(uint32_t lba, uint32_t buf, uint32_t words)
{
    uint32_t i;
    uint32_t bad = 0;

    for (i = 0; i < words; i++)
        if (REG32(buf + 4 * i) != pattern(lba + i / 128, i % 128))
            bad++;
    return (int)bad;
}

static uint32_t write_blocks(uint32_t lba, uint32_t n)
{
    uint32_t i;
    uint32_t st;

    for (i = 0; i < 128 * n; i++)
        REG32(TXBUF + 4 * i) = pattern(lba + i / 128, i % 128);

    wr(R_TX_SADDR, TXBUF);
    wr(R_TX_SIZE, 512 * n);
    wr(R_TX_CFG, 0x10);
    wr(R_SETUP, (511u << 16) | ((n - 1) << 8) | SETUP_EN);

    st = cmd(n > 1 ? 25 : 24, lba, RSP_48, n > 1 ? 3 : 2);
    data_idle();
    st = rd(R_STATUS);
    wr(R_SETUP, 0);
    return st;
}

static void write_test(uint32_t rca)
{
    uint32_t st;

    st = write_blocks(100, 1);
    show("CMD24 write block 100", st);
    st = read_blocks(100, 1);
    show("CMD17 read block 100", st);
    mini_printf("block 100 words wrong %d\r\n", compare(100, RXBUF, 128));

    st = write_blocks(200, 2);
    show("CMD25 write blocks 200 and 201", st);
    st = cmd(13, rca << 16, RSP_48, 0);
    show("CMD13", st);
    st = read_blocks(200, 2);
    show("CMD18 read blocks 200 and 201", st);
    mini_printf("blocks 200 and 201 words wrong %d %d\r\n",
                compare(200, RXBUF, 128),
                compare(201, RXBUF + 512, 128));
}
#endif

int main(void)
{
    uint32_t st;
    uint32_t rca;
    uint32_t tries;
    uint32_t sig;
    int pin;
    int ready = 0;

    bao_init();
    mini_printf("sdio_card start, 1 bit mode\r\n");

    for (pin = 0; pin <= 2; pin++)
        gpio_set_function(GPIO_PORT_C, pin, GPIO_FUNC_AF1);

    REG32(UDMA) |= 1u << 12;

    wr(R_CLKDIV, 0x100 | DIV_INIT);
    wr(R_TIMEOUT, 0xFFFFF);
    mini_printf("CLK_DIV 0x%08x DATA_TIMEOUT 0x%08x\r\n", rd(R_CLKDIV), rd(R_TIMEOUT));

    st = cmd(0, 0, RSP_NONE, 0);
    show("CMD0", st);

    st = cmd(8, 0x1AA, RSP_48, 0);
    show("CMD8", st);

    for (tries = 0; tries < 50 && !ready; tries++) {
        st = cmd(55, 0, RSP_48, 0);
        show("CMD55", st);
        st = cmd(41, 0x40FF8000u, RSP_48NC, 0);
        show("ACMD41", st);
        if ((st & 3) == 1 && (rd(R_RSP0) >> 31))
            ready = 1;
    }
    mini_printf("card ready %d SDHC %d\r\n", ready, (int)((rd(R_RSP0) >> 30) & 1));

    st = cmd(2, 0, RSP_136, 0);
    show("CMD2", st);
    mini_printf("CID 0x%08x 0x%08x 0x%08x 0x%08x\r\n",
                rd(R_RSP0 + 12),
                rd(R_RSP0 + 8),
                rd(R_RSP0 + 4),
                rd(R_RSP0));

    st = cmd(3, 0, RSP_48, 0);
    show("CMD3", st);
    rca = rd(R_RSP0) >> 16;
    mini_printf("RCA 0x%04x\r\n", rca);

    st = cmd(7, rca << 16, RSP_48B, 0);
    show("CMD7", st);

    st = cmd(13, rca << 16, RSP_48, 0);
    show("CMD13", st);
    mini_printf("card state %d\r\n", (int)((rd(R_RSP0) >> 9) & 0xF));

    wr(R_CLKDIV, 0x100 | DIV_DATA);
    mini_printf("CLK_DIV 0x%08x\r\n", rd(R_CLKDIV));

    st = read_blocks(0, 1);
    show("CMD17 read block 0", st);
    mini_printf("block 0 first words 0x%08x 0x%08x 0x%08x 0x%08x\r\n",
                REG32(RXBUF),
                REG32(RXBUF + 4),
                REG32(RXBUF + 8),
                REG32(RXBUF + 12));

    sig = REG32(RXBUF + 508);
    mini_printf("block 0 last word 0x%08x\r\n", sig);
    if ((sig >> 16) == 0xAA55)
        mini_printf("boot signature 55 AA found\r\n");
    else if ((sig & 0xFFFF) == 0x55AA)
        mini_printf("boot signature found, bytes swapped in each word\r\n");
    else
        mini_printf("boot signature not found\r\n");

#if SDIO_WRITE_TEST
    write_test(rca);
#endif

    st = cmd(13, rca << 16, RSP_48, 0);
    show("CMD13", st);
    mini_printf("card state %d\r\n", (int)((rd(R_RSP0) >> 9) & 0xF));
    mini_printf("sdio_card done\r\n");

    for (;;)
        ;
}
