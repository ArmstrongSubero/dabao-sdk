/*
 * main.c: three functions on three BIO cores, checked by the third
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Cores 0 and 1 blink PB2 and PB3. Core 2 counts the rising edges on
 * both pins for 19 ms and sends the two counts to the main CPU.
 * Run python bioc.py main.c before building.
 */

#include "bao.h"
#include "biorun.h"

#define FAST_PIN   2
#define SLOW_PIN   3
#define WATCH_MS   19u

void fast(void);
void slow(void);
void watch(void);

int main(void)
{
    uint32_t a;
    uint32_t b;

    bao_init();

    bio_run(fast, 0);
    bio_run(slow, 1);
    bio_run(watch, 2);

    while (bio_fifo_level(3) < 2u) {
    }

    a = bio_pop_fifo3();
    b = bio_pop_fifo3();
    mini_printf("cores: %u and %u edges\r\n", a, b);

    while (1) {
    }
}

void fast(void)
{
    while (1) {
        high(FAST_PIN);
        pause(1);

        low(FAST_PIN);
        pause(1);
    }
}

void slow(void)
{
    while (1) {
        high(SLOW_PIN);
        pause(2);

        low(SLOW_PIN);
        pause(2);
    }
}

void watch(void)
{
    uint32_t end = clock_count() + WATCH_MS * 700000u;
    uint32_t last = 0;
    uint32_t fast_edges = 0;
    uint32_t slow_edges = 0;

    while ((int32_t)((clock_count() - end) << 2) < 0) {
        uint32_t now = pins_read();
        uint32_t rose = now & ~last;

        if (rose & (1u << FAST_PIN)) {
            fast_edges++;
        }

        if (rose & (1u << SLOW_PIN)) {
            slow_edges++;
        }

        last = now;
    }

    send(3, fast_edges);
    send(3, slow_edges);
}
