/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * I2S audio from the BIO to a UDA1334A DAC
 * Plays a 1 kHz sine at 48 kHz after a few test patterns
 *
 * Wiring to a CJMCU-1334 board
 *   PB5 (header pin 35) --> BCLK
 *   PB4 (header pin 34) --> WSEL
 *   PB3 (header pin 32) --> DIN
 *   3V3 (header pin 36) --> VIN
 *   GND (header pin 33) --> GND
 *   PB14                --> USB serial RX
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/bio_i2s.h"

/* round(16000 sin(2 pi i / 48)): one period of 1 kHz at 48 kHz */
static const int16_t sine48[48] = {
    0, 2088, 4141, 6123, 8000, 9740, 11314, 12694, 13856, 14782, 15455, 15863,
    16000, 15863, 15455, 14782, 13856, 12694, 11314, 9740, 8000, 6123, 4141, 2088,
    0, -2088, -4141, -6123, -8000, -9740, -11314, -12694, -13856, -14782, -15455, -15863,
    -16000, -15863, -15455, -14782, -13856, -12694, -11314, -9740, -8000, -6123, -4141, -2088,
};

#define CHUNK 32

static int16_t s16[2 * CHUNK];
static int32_t s24[2 * CHUNK];
static uint32_t s32[2 * CHUNK];

/* the 24 bit stereo pattern, frame i */
static uint32_t pat_left(uint32_t i)  { return (0x800001u ^ (i * 0x010203u)) & 0xFFFFFFu; }
static uint32_t pat_right(uint32_t i) { return (0x7FFFFEu ^ (i * 0x030201u)) & 0xFFFFFFu; }

/* queue every frame, waiting for room; the gen functions fill one chunk */
static uint32_t s_sine_pos;
static uint32_t gen_sine(uint32_t n)
{
    uint32_t k;
    for (k = 0; k < n; k++) {
        s16[2 * k] = sine48[s_sine_pos % 48u];
        s16[2 * k + 1] = sine48[(s_sine_pos + 12u) % 48u];
        s_sine_pos++;
    }
    return n;
}

static void queue_sine(uint32_t frames)
{
    while (frames) {
        uint32_t n = frames < CHUNK ? frames : CHUNK, done = 0;
        gen_sine(n);
        while (done < n)
            done += bio_i2s_queue16(s16 + 2 * done, n - done);
        frames -= n;
    }
}

static uint32_t s_pat_pos;
static void queue_pattern24(uint32_t frames)
{
    while (frames) {
        uint32_t n = frames < CHUNK ? frames : CHUNK, done = 0, k;
        for (k = 0; k < n; k++) {
            s24[2 * k] = (int32_t)pat_left(s_pat_pos);
            s24[2 * k + 1] = (int32_t)pat_right(s_pat_pos);
            s_pat_pos++;
        }
        while (done < n)
            done += bio_i2s_queue24(s24 + 2 * done, n - done);
        frames -= n;
    }
}

static void queue_pattern32(uint32_t frames)
{
    uint32_t done = 0, k;
    for (k = 0; k < frames; k++) {
        /* low byte set: the DAC keeps only the top 24 bits */
        s32[2 * k] = (pat_left(s_pat_pos) << 8) | 0xA5u;
        s32[2 * k + 1] = (pat_right(s_pat_pos) << 8) | 0x5Au;
        s_pat_pos++;
    }
    while (done < frames)
        done += bio_i2s_queue32(s32 + 2 * done, frames - done);
}

static void queue_pattern16(uint32_t frames)
{
    uint32_t i = 0;
    while (i < frames) {
        uint32_t n = frames - i < CHUNK ? frames - i : CHUNK, done = 0, k;
        for (k = 0; k < n; k++) {
            s16[2 * k] = (int16_t)(0x1234 + 3 * (int32_t)(i + k));
            s16[2 * k + 1] = (int16_t)(-0x4321 - 5 * (int32_t)(i + k));
        }
        while (done < n)
            done += bio_i2s_queue16(s16 + 2 * done, n - done);
        i += n;
    }
}

/* until the feeder has taken every queued frame, then the given time */
static void drain_then(uint32_t us)
{
    while (bio_i2s_pending() != 0) { }
    delay_us(us);
}

int main(void)
{
    bao_init();
    /* First call calibrates for about 5 ms, do it before the timed gap */
    (void)cycles_per_us();
    mini_printf("\r\nbio_i2s: BIO I2S to a UDA1334ATS\r\n");
    mini_printf("pins: BCLK PB5 (35), WS PB4 (34), DIN PB3 (32)\r\n");

    if (bio_init(FCLK_HZ) != 0) {
        mini_printf("bio_init failed\r\n");
        return 1;
    }

    /* 1. 48 kHz: sine, 24 bit pattern, raw 32 bit words */
    if (bio_i2s_init(48000) != 0) {
        mini_printf("bio_i2s_init(48000) failed\r\n");
        return 1;
    }
    mini_printf("rate %u Hz, divider %u\r\n", bio_i2s_rate(), bio_i2s_divider());
    mini_printf("ring holds %u frames\r\n", bio_i2s_space());
    queue_sine(480);                /* queued before the start */
    bio_i2s_start();
    queue_sine(480);
    queue_pattern24(200);
    queue_pattern32(16);
    mini_printf("sine and pattern queued, underruns %u\r\n", bio_i2s_underruns());

    /* 2. nothing queued for 2 ms after the ring runs dry */
    drain_then(2000);
    queue_pattern24(200);
    delay_us(1000);                 /* the new frames are flowing by now */
    mini_printf("underruns in the gap: %u\r\n", bio_i2s_underruns());
    drain_then(1000);
    bio_i2s_stop();
    mini_printf("underruns at stop: %u\r\n", bio_i2s_underruns());

    /* 3. 44.1 kHz, 16 bit pattern */
    if (bio_i2s_init(44100) != 0) {
        mini_printf("bio_i2s_init(44100) failed\r\n");
        return 1;
    }
    mini_printf("rate %u Hz, divider %u\r\n", bio_i2s_rate(), bio_i2s_divider());
    queue_pattern16(300);
    bio_i2s_start();
    drain_then(500);
    bio_i2s_stop();
    mini_printf("44.1 kHz underruns at stop: %u\r\n", bio_i2s_underruns());
    mini_printf("[Done] bio_i2s\r\n");

    /* 4. 1 kHz to listen to, until the board is reset */
    bio_i2s_init(48000);
    s_sine_pos = 0;
    queue_sine(960);
    bio_i2s_start();
    mini_printf("playing 1 kHz at 48 kHz\r\n");
    for (;;) {
        queue_sine(CHUNK);
    }
}
