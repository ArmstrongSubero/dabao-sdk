/*
 * cluster_display.h
 * Armstrong Subero
 * Instrument cluster screen for a 480x320 ST7796S panel
 *
 *   display_init();        once, draws the fixed parts
 *   display_want = ...;    values to show
 *   display_step();        on each pass of the main loop
 *
 * Draws only what changed. CLUSTER_NO_LCD builds without the panel.
 */

#ifndef CLUSTER_DISPLAY_H
#define CLUSTER_DISPLAY_H

#include <stdint.h>

#define LAMP_DOOR     0x01u
#define LAMP_PARK     0x02u
#define LAMP_BELT     0x04u
#define LAMP_BRAKE    0x08u
#define LAMP_CHECK    0x10u
#define LAMP_COUNT    5u

#define BAND_IN_STEP   0u
#define BAND_NO_STATUS 1u
#define BAND_SAFE      2u
#define BAND_REFUSED   3u
#define BAND_RESTARTED 4u
#define BAND_SERVICE   5u
#define BAND_UNPAIRED  6u

#define BAND_ARG_ENROLLED 0x10000u
#define BAND_ARG_STAGED   0x20000u
#define BAND_NONE      0xFFu

typedef struct {
    uint32_t speed_kmh;
    uint32_t rpm;
    uint32_t odometer_km;
    uint32_t lamps;
    uint32_t band;
    uint32_t band_arg;
} display_values_t;

static display_values_t display_want;

#ifdef CLUSTER_NO_LCD

static inline void display_init(void)
{
}

static inline void display_step(void)
{
}

#else

#include "hardware/st7796.h"
#include "cluster_font.h"

#define COL_BACK      RGB565(0x00, 0x00, 0x00)
#define COL_TEXT      RGB565(0xF4, 0xF4, 0xF4)
#define COL_MUTED     RGB565(0x8C, 0x92, 0x9A)
#define COL_OFF       RGB565(0x34, 0x37, 0x3C)
#define COL_RED       RGB565(0xE6, 0x3A, 0x2C)
#define COL_RED_OFF   RGB565(0x5A, 0x1C, 0x17)
#define COL_AMBER     RGB565(0xF2, 0xA9, 0x00)

#define BAND_H        36u
#define DIAL_R_OUT    96
#define DIAL_R_IN     82
#define DIAL_R_LABEL  111
#define DIAL_HALF_W   5
#define TICKS_PER_STEP 4u

typedef struct {
    int16_t cx;
    int16_t cy;
    uint32_t full_scale;
    uint8_t majors;
    uint8_t label_step;
    uint8_t red_from;
    uint8_t lit;
    const char *unit;
    char shown[6];
} dial_t;

static dial_t dial_speed = { 122, 166, 200u, 5, 40, 0xFF, 0, "km/h", "" };
static dial_t dial_rpm = { 358, 166, 8000u, 8, 1, 65, 0, "rpm", "" };

static uint8_t display_tile[32 * 38 * 2];
static char display_odo[12];
static uint32_t display_lamps = 0xFFFFFFFFu;
static uint32_t display_band = BAND_NONE;
static uint32_t display_band_arg;
static uint32_t display_turn;
static uint16_t display_lamp_x[LAMP_COUNT];

static const char *const display_lamp_text[LAMP_COUNT] = {
    "DOOR", "PARK", "BELT", "BRAKE", "CHECK"
};

static inline uint16_t display_blend(uint16_t fg, uint16_t bg, uint32_t a)
{
    uint32_t r = ((fg >> 11) * a + (bg >> 11) * (15u - a) + 7u) / 15u;
    uint32_t g = (((fg >> 5) & 63u) * a + ((bg >> 5) & 63u) * (15u - a)
                  + 7u) / 15u;
    uint32_t b = ((fg & 31u) * a + (bg & 31u) * (15u - a) + 7u) / 15u;

    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint32_t display_glyph(uint32_t x, uint32_t y,
                                     const cluster_font_t *font, char ch,
                                     const uint16_t *shade)
{
    uint32_t index = (uint8_t)ch - font->first;
    const uint8_t *data;
    uint32_t w;
    uint32_t count;
    uint32_t i;

    if (index >= font->count) {
        return 0;
    }
    w = font->widths[index];
    count = w * font->height;
    data = font->data + font->offsets[index];

    for (i = 0; i < count; i++) {
        uint32_t nibble = data[i >> 1];
        uint16_t colour;

        nibble = (i & 1u) ? (nibble & 15u) : (nibble >> 4);
        colour = shade[nibble];
        display_tile[2u * i] = (uint8_t)(colour >> 8);
        display_tile[2u * i + 1u] = (uint8_t)colour;
    }
    lcd_set_window(x, y, w, font->height);
    lcd_push(display_tile, count * 2u);
    return w;
}

static inline void display_shades(uint16_t fg, uint16_t bg, uint16_t *shade)
{
    uint32_t a;

    for (a = 0; a < 16u; a++) {
        shade[a] = display_blend(fg, bg, a);
    }
}

static inline uint32_t display_text_width(const cluster_font_t *font,
                                          const char *s)
{
    uint32_t w = 0;

    while (*s) {
        uint32_t index = (uint8_t)*s++ - font->first;

        if (index < font->count) {
            w += font->widths[index];
        }
    }
    return w;
}

static inline void display_text(uint32_t x, uint32_t y,
                                const cluster_font_t *font, const char *s,
                                uint16_t fg, uint16_t bg)
{
    uint16_t shade[16];

    display_shades(fg, bg, shade);
    while (*s) {
        x += display_glyph(x, y, font, *s++, shade);
    }
}

static inline char *display_put_number(char *p, uint32_t value,
                                       uint32_t min_digits)
{
    char digits[10];
    uint32_t n = 0;

    do {
        digits[n++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u || n < min_digits);
    while (n) {
        *p++ = digits[--n];
    }
    *p = 0;
    return p;
}

static inline char *display_put_text(char *p, const char *s)
{
    while (*s) {
        *p++ = *s++;
    }
    *p = 0;
    return p;
}

static inline uint16_t display_tick_colour(const dial_t *d, uint32_t i)
{
    if (i >= d->red_from) {
        return (i < d->lit) ? COL_RED : COL_RED_OFF;
    }
    return (i < d->lit) ? COL_TEXT : COL_OFF;
}

/* How much of a pixel tick i covers, 0 to 4 quarter samples. */
static inline uint32_t display_tick_cover(const dial_t *d, uint32_t i,
                                          int32_t px, int32_t py)
{
    int32_t dc = dial_cos[2u * i + 1u];
    int32_t ds = dial_sin[2u * i + 1u];
    uint32_t cover = 0;
    uint32_t s;

    for (s = 0; s < 4u; s++) {
        int32_t x = 4 * (px - d->cx) + ((s & 1u) ? 1 : -1);
        int32_t y = 4 * (d->cy - py) + ((s & 2u) ? 1 : -1);
        int32_t along = (x * dc + y * ds) / 16384;
        int32_t across = (x * ds - y * dc) / 16384;

        if (along >= 4 * DIAL_R_IN && along <= 4 * DIAL_R_OUT
            && across >= -DIAL_HALF_W && across <= DIAL_HALF_W) {
            cover++;
        }
    }
    return cover;
}

/* Draw the tile around tick i, with the parts of its neighbours in it */
static inline void display_tick(const dial_t *d, uint32_t i)
{
    int32_t dc = dial_cos[2u * i + 1u];
    int32_t ds = dial_sin[2u * i + 1u];
    int32_t xa = d->cx + (DIAL_R_IN * dc) / 16384;
    int32_t ya = d->cy - (DIAL_R_IN * ds) / 16384;
    int32_t xb = d->cx + (DIAL_R_OUT * dc) / 16384;
    int32_t yb = d->cy - (DIAL_R_OUT * ds) / 16384;
    int32_t x0 = (xa < xb ? xa : xb) - 2;
    int32_t y0 = (ya < yb ? ya : yb) - 2;
    int32_t x1 = (xa > xb ? xa : xb) + 2;
    int32_t y1 = (ya > yb ? ya : yb) + 2;
    uint32_t first = (i >= 3u) ? i - 3u : 0u;
    uint32_t last = (i + 3u < DIAL_TICKS) ? i + 3u : DIAL_TICKS - 1u;
    uint32_t n = 0;
    int32_t px;
    int32_t py;
    uint32_t j;

    for (py = y0; py <= y1; py++) {
        for (px = x0; px <= x1; px++) {
            uint16_t colour = COL_BACK;

            for (j = first; j <= last; j++) {
                uint32_t cover = display_tick_cover(d, j, px, py);

                if (cover) {
                    colour = display_blend(display_tick_colour(d, j),
                                           COL_BACK, (cover * 15u) / 4u);
                    break;
                }
            }
            display_tile[n++] = (uint8_t)(colour >> 8);
            display_tile[n++] = (uint8_t)colour;
        }
    }
    lcd_set_window((uint32_t)x0, (uint32_t)y0,
                   (uint32_t)(x1 - x0 + 1), (uint32_t)(y1 - y0 + 1));
    lcd_push(display_tile, n);
}

static inline void display_dial_fixed(dial_t *d)
{
    char text[8];
    uint32_t i;
    uint32_t j;

    d->lit = 0;
    for (i = 0; i < DIAL_TICKS; i++) {
        display_tick(d, i);
    }
    for (j = 0; j <= d->majors; j++) {
        uint32_t k = 2u * ((j * DIAL_TICKS) / d->majors);
        int32_t x = d->cx + (DIAL_R_LABEL * dial_cos[k]) / 16384;
        int32_t y = d->cy - (DIAL_R_LABEL * dial_sin[k]) / 16384;
        uint32_t w;

        display_put_number(text, j * d->label_step, 1);
        w = display_text_width(&font_small, text);
        display_text((uint32_t)(x - (int32_t)w / 2),
                     (uint32_t)(y - font_small.height / 2),
                     &font_small, text, COL_MUTED, COL_BACK);
    }
    i = display_text_width(&font_small, d->unit);
    display_text((uint32_t)d->cx - i / 2u, (uint32_t)d->cy + 26u,
                 &font_small, d->unit, COL_MUTED, COL_BACK);
    d->shown[0] = 0;
}

/* Moves the lit part of a dial towards the value. Returns 1 if it drew. */
static inline uint32_t display_dial_ticks(dial_t *d, uint32_t value)
{
    uint32_t want = (value * DIAL_TICKS + d->full_scale / 2u) / d->full_scale;
    uint32_t n;

    if (want > DIAL_TICKS) {
        want = DIAL_TICKS;
    }
    if (want == d->lit) {
        return 0;
    }
    for (n = 0; n < TICKS_PER_STEP && want != d->lit; n++) {
        if (want > d->lit) {
            d->lit++;
            display_tick(d, d->lit - 1u);
        } else {
            d->lit--;
            display_tick(d, d->lit);
        }
    }
    return 1;
}

/* The number in the middle of a dial. Returns 1 if it drew. */
static inline uint32_t display_dial_number(dial_t *d, uint32_t value)
{
    char text[6];
    uint16_t shade[16];
    uint32_t cell = font_big_widths[0];
    uint32_t len;
    uint32_t old = 0;
    uint32_t x;
    uint32_t y = (uint32_t)d->cy - 26u;
    uint32_t i;

    len = (uint32_t)(display_put_number(text, value, 1) - text);
    while (d->shown[old]) {
        old++;
    }
    for (i = 0; i <= len; i++) {
        if (text[i] != d->shown[i]) {
            break;
        }
    }
    if (i > len) {
        return 0;
    }
    if (len != old) {
        lcd_fill((uint32_t)d->cx - 2u * cell, y, 4u * cell,
                 font_big.height, COL_BACK);
        d->shown[0] = 0;
    }
    display_shades(COL_TEXT, COL_BACK, shade);
    x = (uint32_t)d->cx - (len * cell) / 2u;
    for (i = 0; i < len; i++) {
        if (len != old || text[i] != d->shown[i]) {
            display_glyph(x + i * cell, y, &font_big, text[i], shade);
        }
    }
    for (i = 0; i <= len; i++) {
        d->shown[i] = text[i];
    }
    return 1;
}

static inline uint32_t display_odometer(uint32_t km)
{
    char text[12];
    uint16_t shade[16];
    uint32_t x = 16;
    uint32_t drew = 0;
    uint32_t i;

    display_put_text(display_put_number(text, km, 6), " km");
    display_shades(COL_TEXT, COL_BACK, shade);
    for (i = 0; text[i]; i++) {
        uint32_t index = (uint8_t)text[i] - font_medium.first;

        if (text[i] != display_odo[i]) {
            display_glyph(x, 281, &font_medium, text[i], shade);
            display_odo[i] = text[i];
            drew = 1;
        }
        x += font_medium.widths[index];
    }
    display_odo[i] = 0;
    return drew;
}

static inline uint32_t display_lamp_step(uint32_t lamps)
{
    uint32_t i;

    for (i = 0; i < LAMP_COUNT; i++) {
        uint32_t bit = 1u << i;

        if ((lamps ^ display_lamps) & bit) {
            uint16_t on = (bit == LAMP_CHECK) ? COL_AMBER : COL_RED;

            display_text(display_lamp_x[i], 286, &font_small,
                         display_lamp_text[i],
                         (lamps & bit) ? on : COL_OFF, COL_BACK);
            display_lamps = (display_lamps & ~bit) | (lamps & bit);
            return 1;
        }
    }
    return 0;
}

static inline uint32_t display_band_step(uint32_t band, uint32_t arg)
{
    static const char hex[] = "0123456789abcdef";
    char text[80];
    char *p = text;
    uint16_t back = COL_RED;
    uint16_t ink = COL_TEXT;
    uint32_t w;

    if (band == display_band && arg == display_band_arg) {
        return 0;
    }
    if (band == BAND_IN_STEP) {
        p = display_put_text(p, "In step with the engine, trip ");
        p = display_put_number(p, arg & 0xFFFFu, 1);
        if (arg & BAND_ARG_ENROLLED) {
            p = display_put_text(p, ", enrolled");
        }
        if (arg & BAND_ARG_STAGED) {
            p = display_put_text(p, ", update staged");
        }
        lcd_fill(0, 0, LCD_W, BAND_H, COL_BACK);
        display_text(16, 9, &font_small, text, COL_MUTED, COL_BACK);
        display_band = band;
        display_band_arg = arg;
        return 1;
    }
    if (band == BAND_NO_STATUS) {
        display_put_text(p, "No status from the engine");
    } else if (band == BAND_SAFE) {
        p = display_put_text(p, "Engine in safe state, code 0x");
        *p++ = hex[(arg >> 8) & 15u];
        *p++ = hex[(arg >> 4) & 15u];
        *p++ = hex[arg & 15u];
        *p = 0;
    } else if (band == BAND_REFUSED) {
        display_put_text(p, "Frame refused, bad authentication");
    } else if (band == BAND_UNPAIRED) {
        display_put_text(p, "Not paired with an engine");
        back = COL_AMBER;
        ink = COL_BACK;
    } else if (band == BAND_SERVICE) {
        display_put_text(p, "Engine in service mode");
        back = COL_AMBER;
        ink = COL_BACK;
    } else {
        p = display_put_text(p, "Engine restarted, trip ");
        display_put_number(p, arg & 0xFFFFu, 1);
        back = COL_AMBER;
        ink = COL_BACK;
    }
    w = display_text_width(&font_medium, text);
    lcd_fill(0, 0, LCD_W, BAND_H, back);
    display_text((LCD_W - w) / 2u, 4, &font_medium, text, ink, back);
    display_band = band;
    display_band_arg = arg;
    return 1;
}

static inline void display_init(void)
{
    uint32_t x = LCD_W - 14u;
    uint32_t i;

    lcd_init();
    lcd_fill(0, 0, LCD_W, LCD_H, COL_BACK);
    lcd_fill(16, 268, LCD_W - 32u, 1, COL_OFF);
    display_dial_fixed(&dial_speed);
    display_dial_fixed(&dial_rpm);

    for (i = LAMP_COUNT; i > 0u; i--) {
        x -= display_text_width(&font_small, display_lamp_text[i - 1u]);
        display_lamp_x[i - 1u] = (uint16_t)x;
        x -= 16u;
    }
    display_odo[0] = 0;
    display_lamps = 0xFFFFFFFFu;
    display_band = BAND_NONE;
    display_turn = 0;
}

/* One piece of work. The parts take turns, so none of them starves. */
static inline void display_step(void)
{
    uint32_t tries;

    for (tries = 0; tries < 7u; tries++) {
        uint32_t drew = 0;

        switch (display_turn) {
        case 0:
            drew = display_band_step(display_want.band,
                                     display_want.band_arg);
            break;
        case 1:
            drew = display_dial_ticks(&dial_speed, display_want.speed_kmh);
            break;
        case 2:
            drew = display_dial_ticks(&dial_rpm, display_want.rpm);
            break;
        case 3:
            drew = display_dial_number(&dial_speed, display_want.speed_kmh);
            break;
        case 4:
            drew = display_dial_number(&dial_rpm, display_want.rpm);
            break;
        case 5:
            drew = display_odometer(display_want.odometer_km);
            break;
        default:
            drew = display_lamp_step(display_want.lamps);
            break;
        }
        display_turn = (display_turn + 1u) % 7u;
        if (drew) {
            return;
        }
    }
}

#endif

#endif
