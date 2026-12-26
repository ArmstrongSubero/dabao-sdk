/*
 * st7796.h
 * Armstrong Subero
 * ST7796S 480x320 panel on SPI2
 *
 * Uses the hardware CS0, since SPI calls return before the last byte is
 * out. RS waits LCD_SETTLE_US for the same reason.
 *
 * Wiring
 *   SCK   PC0
 *   MOSI  PC1
 *   CS    PC3
 *   RS    PB2, also called DC
 *   RST   PB3
 *   VCC   3V3, GND GND, BLK 3V3
 */

#ifndef ST7796_H
#define ST7796_H

#include <stdint.h>
#include "bao.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "bao/stdlib.h"

#define LCD_W           480u
#define LCD_H           320u
#define LCD_SPI         2u
#define LCD_CS_PORT     GPIO_PORT_C
#define LCD_CS_PIN      3u
#define LCD_DC_PORT     GPIO_PORT_B
#define LCD_DC_PIN      2u
#define LCD_RST_PORT    GPIO_PORT_B
#define LCD_RST_PIN     3u

/* SPI clock is 99.8 MHz / (2 * LCD_CLKDIV) */
#ifndef LCD_CLKDIV
#define LCD_CLKDIV      3u
#endif

/* Wait before RS changes, longer than one byte takes on the wire */
#ifndef LCD_SETTLE_US
#define LCD_SETTLE_US   4u
#endif

/* 1 sends Display Inversion On, for modules whose colours read inverted */
#ifndef LCD_INVERT
#define LCD_INVERT      0
#endif

/* 0xE8 is landscape, 0x28 is landscape turned half a turn */
#ifndef LCD_MADCTL
#define LCD_MADCTL      0xE8u
#endif

#define LCD_CHUNK       256u

#define RGB565(r, g, b) \
    ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))

static uint8_t lcd_chunk[LCD_CHUNK];

static uint8_t lcd_dc_level = 1u;

static inline void lcd_dc(uint8_t level)
{
    if (level == lcd_dc_level) {
        return;
    }
    delay_us(LCD_SETTLE_US);
    gpio_put(LCD_DC_PORT, LCD_DC_PIN, level);
    lcd_dc_level = level;
}

static inline void lcd_wait_ms(uint32_t ms)
{
    uint64_t until = millis() + ms;

    while (millis() < until) {
    }
}

static inline void lcd_cmd(uint8_t c)
{
    lcd_dc(0);
    spi_write_blocking(LCD_SPI, &c, 1, LCD_CLKDIV);
}

static inline void lcd_dat(uint8_t d)
{
    lcd_dc(1);
    spi_write_blocking(LCD_SPI, &d, 1, LCD_CLKDIV);
}

static inline void lcd_seq(const uint8_t *bytes, uint32_t count)
{
    uint32_t i;

    lcd_cmd(bytes[0]);
    for (i = 1; i < count; i++) {
        lcd_dat(bytes[i]);
    }
}

static inline void lcd_set_window(uint32_t x, uint32_t y,
                                  uint32_t w, uint32_t h)
{
    uint32_t x1 = x + w - 1u;
    uint32_t y1 = y + h - 1u;
    uint8_t span[4];

    span[0] = (uint8_t)(x >> 8);
    span[1] = (uint8_t)x;
    span[2] = (uint8_t)(x1 >> 8);
    span[3] = (uint8_t)x1;
    lcd_cmd(0x2A);
    lcd_dc(1);
    spi_write_blocking(LCD_SPI, span, 4, LCD_CLKDIV);

    span[0] = (uint8_t)(y >> 8);
    span[1] = (uint8_t)y;
    span[2] = (uint8_t)(y1 >> 8);
    span[3] = (uint8_t)y1;
    lcd_cmd(0x2B);
    lcd_dc(1);
    spi_write_blocking(LCD_SPI, span, 4, LCD_CLKDIV);

    lcd_cmd(0x2C);
}

/* Pixel bytes into the open window, high byte first */
static inline void lcd_push(const uint8_t *bytes, uint32_t len)
{
    lcd_dc(1);
    while (len) {
        uint32_t n = (len > LCD_CHUNK) ? LCD_CHUNK : len;

        spi_write_blocking(LCD_SPI, bytes, n, LCD_CLKDIV);
        bytes += n;
        len -= n;
    }
}

static inline void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            uint16_t colour)
{
    uint32_t total = w * h * 2u;
    uint32_t i;

    if (w == 0u || h == 0u) {
        return;
    }
    for (i = 0; i < LCD_CHUNK; i += 2u) {
        lcd_chunk[i] = (uint8_t)(colour >> 8);
        lcd_chunk[i + 1u] = (uint8_t)colour;
    }
    lcd_set_window(x, y, w, h);
    lcd_dc(1);
    while (total) {
        uint32_t n = (total > LCD_CHUNK) ? LCD_CHUNK : total;

        spi_write_blocking(LCD_SPI, lcd_chunk, n, LCD_CLKDIV);
        total -= n;
    }
}

static inline void lcd_init(void)
{
    static const uint8_t set_on_1[] = { 0xF0, 0xC3 };
    static const uint8_t set_on_2[] = { 0xF0, 0x96 };
    static const uint8_t madctl[] = { 0x36, 0x48 };
    static const uint8_t colmod[] = { 0x3A, 0x55 };
    static const uint8_t inversion[] = { 0xB4, 0x01 };
    static const uint8_t porch[] = { 0xB7, 0xC6 };
    static const uint8_t function[] = { 0xB6, 0x80, 0x02, 0x3B };
    static const uint8_t power_1[] = { 0xC0, 0x80, 0x65 };
    static const uint8_t power_2[] = { 0xC1, 0x13 };
    static const uint8_t vcom[] = { 0xC5, 0x24 };
    static const uint8_t output[] = {
        0xE8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33
    };
    static const uint8_t gamma_p[] = {
        0xE0, 0xF0, 0x09, 0x13, 0x12, 0x12, 0x2B, 0x3C, 0x44,
        0x4B, 0x1B, 0x18, 0x17, 0x1D, 0x21
    };
    static const uint8_t gamma_n[] = {
        0xE1, 0xF0, 0x09, 0x13, 0x0C, 0x0D, 0x27, 0x3B, 0x44,
        0x4D, 0x0B, 0x17, 0x17, 0x1D, 0x21
    };
    static const uint8_t set_off_1[] = { 0xF0, 0x3C };
    static const uint8_t set_off_2[] = { 0xF0, 0x69 };
    static const uint8_t tearing[] = { 0x35, 0x00 };
    static const uint8_t rotation[] = { 0x36, LCD_MADCTL };

    (spi_init)(LCD_SPI);

    gpio_set_function(LCD_CS_PORT, LCD_CS_PIN, GPIO_FUNC_AF2);
    gpio_set_dir(LCD_CS_PORT, LCD_CS_PIN, true);

    gpio_init(LCD_DC_PORT, LCD_DC_PIN);
    gpio_init(LCD_RST_PORT, LCD_RST_PIN);
    gpio_set_dir(LCD_DC_PORT, LCD_DC_PIN, true);
    gpio_set_dir(LCD_RST_PORT, LCD_RST_PIN, true);
    gpio_put(LCD_DC_PORT, LCD_DC_PIN, 1);
    lcd_dc_level = 1u;

    gpio_put(LCD_RST_PORT, LCD_RST_PIN, 1);
    lcd_wait_ms(10);
    gpio_put(LCD_RST_PORT, LCD_RST_PIN, 0);
    lcd_wait_ms(120);
    gpio_put(LCD_RST_PORT, LCD_RST_PIN, 1);
    lcd_wait_ms(120);

    lcd_seq(set_on_1, sizeof(set_on_1));
    lcd_seq(set_on_2, sizeof(set_on_2));
    lcd_seq(madctl, sizeof(madctl));
    lcd_seq(colmod, sizeof(colmod));
    lcd_seq(inversion, sizeof(inversion));
    lcd_seq(porch, sizeof(porch));
    lcd_seq(function, sizeof(function));
    lcd_seq(power_1, sizeof(power_1));
    lcd_seq(power_2, sizeof(power_2));
    lcd_seq(vcom, sizeof(vcom));
    lcd_seq(output, sizeof(output));
    lcd_seq(gamma_p, sizeof(gamma_p));
    lcd_seq(gamma_n, sizeof(gamma_n));
    lcd_seq(set_off_1, sizeof(set_off_1));
    lcd_seq(set_off_2, sizeof(set_off_2));

    lcd_cmd(0x11);
    lcd_wait_ms(120);

    lcd_seq(tearing, sizeof(tearing));
#if LCD_INVERT
    lcd_cmd(0x21);
#endif
    lcd_cmd(0x29);
    lcd_wait_ms(25);

    lcd_seq(rotation, sizeof(rotation));
}

#endif
