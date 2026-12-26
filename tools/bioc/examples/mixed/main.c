/*
 * main.c: an assembly program and a C function started the same way
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Core 0 runs bio/strobe.s, a 200 kHz square wave on PB2. Core 1 runs
 * the C function below, which counts its edges for one millisecond.
 * Run python bioc.py main.c before building.
 */

#include "bao.h"
#include "biorun.h"

#define WAVE_PIN   2

void count_edges(uint32_t pin, uint32_t clocks);

int main(void)
{
    bao_init();

    bio_pins(1u << WAVE_PIN);
    bio_run_every(strobe, 0, 400000u, 1u << WAVE_PIN);
    bio_run(count_edges, 1, WAVE_PIN, BIO_MS(1));

    mini_printf("mixed: %u edges in 1 ms\r\n", bio_get(1));

    while (1) {
    }
}

void count_edges(uint32_t pin, uint32_t clocks)
{
    while (1) {
        uint32_t start = mark();
        uint32_t last = sample(pin);
        uint32_t edges = 0;

        while (since(start) < clocks) {
            uint32_t now = sample(pin);

            if (now && !last) {
                edges++;
            }

            last = now;
        }

        put(edges);
    }
}
