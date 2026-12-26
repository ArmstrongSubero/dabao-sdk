/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * 640x480 VGA from the BIO, 64 colours
 *
 *   core 0  HSYNC and VSYNC
 *   core 1  pixels
 *   core 2  framebuffer to FIFO 1
 * Pixel clock is 700 MHz / 28 = 25 MHz. A framebuffer byte is RRGGBB.
 *
 * Wiring to a VGA connector
 *   PC12 (R1) --> 390R --> pin 1 RED
 *   PC11 (R0) --> 820R --> pin 1 RED
 *   PC10 (G1) --> 390R --> pin 2 GREEN
 *   PC9  (G0) --> 820R --> pin 2 GREEN
 *   PC8  (B1) --> 390R --> pin 3 BLUE
 *   PC7  (B0) --> 820R --> pin 3 BLUE
 *   PB4       --> 100R --> pin 13 HSYNC
 *   PB5       --> 100R --> pin 14 VSYNC
 *   GND       --> pins 5, 6, 7, 8 and 10
 *   PB14      --> USB serial RX
 */

#include "bao.h"
#include "hardware/bio.h"
#include "bao/platform.h"

#define VGA_W           640
#define VGA_H           480
#define VGA_DIV         28u
#define VGA_WINDOW      0u

#define SYNC_CORE       0u
#define PIXEL_CORE      1u
#define FEED_CORE       2u

#define PIN_HSYNC       4u
#define PIN_VSYNC       5u
#define PIN_COLOUR0     23u
#define COLOUR_PINS     6u

#define IOX_DRVSELC     (*(volatile uint32_t *)(IOX_BASE + 0x268u))
#define DRV_12MA        3u

#define RGB(r, g, b)    ((uint8_t)(((r) << 4) | ((g) << 2) | (b)))

/*
 * Sync core, 800 quantum waits a line. Starts in the blanking.
 * Constants use shifts since bits 24:20 decode as a register read.
 */
static const uint32_t vga_sync_code[] = {
    0x00300193,  /* 000: addi x3,x0,3 */
    0x00419193,  /* 004: slli x3,x3,0x4 */
    0x00100513,  /* 008: addi x10,x0,1 */
    0x00451513,  /* 00C: slli x10,x10,0x4 */
    0x00018D13,  /* 010: addi x26,x3,0 */
    0x00018A93,  /* 014: addi x21,x3,0 */
    0x00018C13,  /* 018: addi x24,x3,0 */
    0x1E000613,  /* 01C: addi x12,x0,480 */
    0x1EA00693,  /* 020: addi x13,x0,490 */
    0x1EC00713,  /* 024: addi x14,x0,492 */
    0x20D00793,  /* 028: addi x15,x0,525 */
    0x1E000313,  /* 02C: addi x6,x0,480 */
    0x00000493,  /* 030: addi x9,x0,0 */
    0x00000A13,  /* 034: addi x20,x0,0 */
    0x00048E13,  /* 038: addi x28,x9,0 */
    0x28D00293,  /* 03C: addi x5,x0,653 */
    0x00000A13,  /* 040: addi x20,x0,0 */
    0x40D30233,  /* 044: sub x4,x6,x13 */
    0x00123213,  /* 048: sltiu x4,x4,1 */
    0x00521213,  /* 04C: slli x4,x4,0x5 */
    0x00000A13,  /* 050: addi x20,x0,0 */
    0x0041CBB3,  /* 054: xor x23,x3,x4 */
    0x00000A13,  /* 058: addi x20,x0,0 */
    0x40E30233,  /* 05C: sub x4,x6,x14 */
    0x00123213,  /* 060: sltiu x4,x4,1 */
    0x00521B13,  /* 064: slli x22,x4,0x5 */
    0x00000A13,  /* 068: addi x20,x0,0 */
    0xFFF28293,  /* 06C: addi x5,x5,-1 */
    0xFE029CE3,  /* 070: bne x5,x0,68 <l1> */
    0x00000A13,  /* 074: addi x20,x0,0 */
    0x02000B93,  /* 078: addi x23,x0,32 */
    0x05F00293,  /* 07C: addi x5,x0,95 */
    0x00000A13,  /* 080: addi x20,x0,0 */
    0xFFF28293,  /* 084: addi x5,x5,-1 */
    0xFE029CE3,  /* 088: bne x5,x0,80 <l2> */
    0x00000A13,  /* 08C: addi x20,x0,0 */
    0x00050B13,  /* 090: addi x22,x10,0 */
    0x02B00293,  /* 094: addi x5,x0,43 */
    0x00000A13,  /* 098: addi x20,x0,0 */
    0xFFF28293,  /* 09C: addi x5,x5,-1 */
    0xFE029CE3,  /* 0A0: bne x5,x0,98 <l3> */
    0x00000A13,  /* 0A4: addi x20,x0,0 */
    0x00130313,  /* 0A8: addi x6,x6,1 */
    0x00000A13,  /* 0AC: addi x20,x0,0 */
    0x00F31463,  /* 0B0: bne x6,x15,b8 <keep> */
    0x00000313,  /* 0B4: addi x6,x0,0 */
    0x00000A13,  /* 0B8: addi x20,x0,0 */
    0x00C334B3,  /* 0BC: sltu x9,x6,x12 */
    0xF75FF06F,  /* 0C0: jal x0,34 <line> */
};

/* Pixel core, four pixels from each FIFO word */
static const uint32_t vga_pixel_code[] = {
    0x1F800D37,  /* 000: lui x26,0x1f800 */
    0x000D0C13,  /* 004: addi x24,x26,0 # 1f800000 <word+0x1f7fffe0> */
    0x00000A93,  /* 008: addi x21,x0,0 */
    0x00100D93,  /* 00C: addi x27,x0,1 */
    0x0A000493,  /* 010: addi x9,x0,160 */
    0x00048393,  /* 014: addi x7,x9,0 */
    0x000F0293,  /* 018: addi x5,x30,0 */
    0x00100E93,  /* 01C: addi x29,x0,1 */
    0x00088513,  /* 020: addi x10,x17,0 */
    0x00000A13,  /* 024: addi x20,x0,0 */
    0x01751A93,  /* 028: slli x21,x10,0x17 */
    0x00000A13,  /* 02C: addi x20,x0,0 */
    0x00F51A93,  /* 030: slli x21,x10,0xf */
    0xFFF38393,  /* 034: addi x7,x7,-1 */
    0x00000A13,  /* 038: addi x20,x0,0 */
    0x00751A93,  /* 03C: slli x21,x10,0x7 */
    0x00000A13,  /* 040: addi x20,x0,0 */
    0x00155A93,  /* 044: srli x21,x10,0x1 */
    0xFC039CE3,  /* 048: bne x7,x0,20 <word> */
    0x00000A13,  /* 04C: addi x20,x0,0 */
    0x00000A93,  /* 050: addi x21,x0,0 */
    0x00048393,  /* 054: addi x7,x9,0 */
    0xFC1FF06F,  /* 058: jal x0,18 <line> */
};

/* Feeder core, copies the framebuffer into FIFO 1 */
static const uint32_t vga_feed_code[] = {
    0x00090413,  /* 000: addi x8,x18,0 */
    0x00090493,  /* 004: addi x9,x18,0 */
    0x00040513,  /* 008: addi x10,x8,0 */
    0x00052583,  /* 00C: lw x11,0(x10) */
    0x00058893,  /* 010: addi x17,x11,0 */
    0x00450513,  /* 014: addi x10,x10,4 */
    0xFE951AE3,  /* 018: bne x10,x9,c <loop> */
    0xFEDFF06F,  /* 01C: jal x0,8 <frame> */
};

static uint8_t s_fb[VGA_H][VGA_W] __attribute__((aligned(4096)));

static const uint8_t s_bars[8] = {
    RGB(3, 3, 3),
    RGB(3, 3, 0),
    RGB(0, 3, 3),
    RGB(0, 3, 0),
    RGB(3, 0, 3),
    RGB(3, 0, 0),
    RGB(0, 0, 3),
    RGB(1, 1, 1),
};

static void fill(int x, int y, int w, int h, uint8_t c)
{
    int i, j;

    for (j = y; j < y + h; j++) {
        for (i = x; i < x + w; i++) {
            s_fb[j][i] = c;
        }
    }
}

static void draw_pattern(void)
{
    int i, x, y;

    fill(0, 0, VGA_W, VGA_H, 0);

    fill(0, 0, VGA_W, 1, RGB(3, 3, 3));
    fill(0, VGA_H - 1, VGA_W, 1, RGB(3, 3, 3));
    fill(0, 0, 1, VGA_H, RGB(3, 3, 3));
    fill(VGA_W - 1, 0, 1, VGA_H, RGB(3, 3, 3));

    for (i = 0; i < 8; i++) {
        fill(16 + i * 76, 16, 76, 160, s_bars[i]);
    }

    for (i = 0; i < 64; i++) {
        x = 16 + (i % 16) * 38;
        y = 192 + (i / 16) * 32;
        fill(x, y, 38, 32, (uint8_t)i);
    }

    for (y = 336; y < 464; y++) {
        for (x = 16; x < 312; x++) {
            s_fb[y][x] = ((x ^ y) & 1) ? RGB(3, 3, 3) : 0;
        }
    }

    for (i = 0; i < 4; i++) {
        fill(328 + i * 74, 336, 74, 40, RGB(i, 0, 0));
        fill(328 + i * 74, 380, 74, 40, RGB(0, i, 0));
        fill(328 + i * 74, 424, 74, 40, RGB(0, 0, i));
    }
}

static void dcache_flush(void)
{
    __asm__ volatile (
        "fence\n"
        ".word 0x500F\n"
        "nop\n"
        "nop\n"
        "nop\n"
        "nop\n"
        ::: "memory"
    );
}

static int vga_start(void)
{
    uint32_t i;
    uint32_t cfg;
    uint32_t base = (uint32_t)(uintptr_t)&s_fb[0][0];

    if (bio_load_code_words(SYNC_CORE, vga_sync_code,
                            sizeof(vga_sync_code) / 4) != 0) {
        return -1;
    }
    if (bio_load_code_words(PIXEL_CORE, vga_pixel_code,
                            sizeof(vga_pixel_code) / 4) != 0) {
        return -1;
    }
    if (bio_load_code_words(FEED_CORE, vga_feed_code,
                            sizeof(vga_feed_code) / 4) != 0) {
        return -1;
    }

    bio_set_divider(SYNC_CORE, VGA_DIV, 0);
    bio_set_divider(PIXEL_CORE, VGA_DIV, 0);

    if (bio_allow_range(VGA_WINDOW, base, sizeof(s_fb)) != 0) {
        return -1;
    }

    bio_map_pin(PIN_HSYNC);
    bio_map_pin(PIN_VSYNC);
    for (i = 0; i < COLOUR_PINS; i++) {
        uint32_t pc = PIN_COLOUR0 + i - 16u;

        IOX_DRVSELC = (IOX_DRVSELC & ~(3u << (2u * pc)))
                    | (DRV_12MA << (2u * pc));
        bio_map_pin(PIN_COLOUR0 + i);
    }

    cfg = BIO_SFR_CONFIG & ~0x7u;
    BIO_SFR_CONFIG = cfg | BIO_CONFIG_SNAP_OUT_EN
                   | BIO_CONFIG_SNAP_OUT_WHICH(PIXEL_CORE);

    bio_start_cores((1u << SYNC_CORE) | (1u << PIXEL_CORE) | (1u << FEED_CORE));

    BIO_SFR_TXF2 = base;
    BIO_SFR_TXF2 = base + sizeof(s_fb);
    memory_fence();
    return 0;
}

int main(void)
{
    uint32_t n = 0;

    bao_init();
    mini_printf("\r\nbio_vga: 640x480 VGA from the BIO\r\n");

    if (bio_init(FCLK_HZ) != 0) {
        mini_printf("bio_init failed\r\n");
        while (1) {
        }
    }

    draw_pattern();
    memory_fence();
    dcache_flush();

    if (vga_start() != 0) {
        mini_printf("vga_start failed\r\n");
        while (1) {
        }
    }

    mini_printf("pixel clock %u Hz, line %u Hz\r\n",
                (unsigned)(FCLK_HZ / VGA_DIV),
                (unsigned)(FCLK_HZ / VGA_DIV / 800u));

    while (1) {
        delay_ms(1000);
        mini_printf("[%u] pc %03x %03x %03x trap %u%u%u\r\n", (unsigned)n++,
                    (unsigned)bio_core_pc(SYNC_CORE),
                    (unsigned)bio_core_pc(PIXEL_CORE),
                    (unsigned)bio_core_pc(FEED_CORE),
                    (unsigned)bio_core_trapped(SYNC_CORE),
                    (unsigned)bio_core_trapped(PIXEL_CORE),
                    (unsigned)bio_core_trapped(FEED_CORE));
    }
}
