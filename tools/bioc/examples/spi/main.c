/*
 * main.c: an SPI master written out in C on one BIO core
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Mode 0, most significant bit first, 1 MHz. Clock on PB2 and data out
 * on PB3. Data in is read from PB3 as well, so every byte comes back.
 * For a real device, give its data out pin as the third argument.
 * Run python bioc.py main.c before building.
 */

#include "bao.h"
#include "biorun.h"

#define SCK_PIN    2
#define MOSI_PIN   3
#define MISO_PIN   3
#define CLOCK_HZ   1000000u

void spi(uint32_t sck, uint32_t mosi, uint32_t miso);

int main(void)
{
    static const uint8_t out[] = { 0xA5, 0x3C, 0x00, 0xFF, 0x81, 0x7E };
    uint32_t i;
    uint32_t good = 0;

    bao_init();

    bio_run_every(spi, 0, 2u * CLOCK_HZ, SCK_PIN, MOSI_PIN, MISO_PIN);

    for (i = 0; i < sizeof(out); i++) {
        uint32_t in;

        bio_put(0, out[i]);
        in = bio_get(0);
        mini_printf("0x%02x out, 0x%02x in\r\n", out[i], in);

        if (in == out[i]) {
            good++;
        }
    }

    mini_printf("spi: %u of %u\r\n", good, (uint32_t)sizeof(out));

    while (1) {
    }
}

void spi(uint32_t sck, uint32_t mosi, uint32_t miso)
{
    drive(sck, 0);

    while (1) {
        uint32_t out = get();
        uint32_t in = 0;
        uint32_t i;

        for (i = 0; i < 8u; i++) {
            drive(mosi, (out >> 7) & 1u);
            out <<= 1;
            tick();

            drive(sck, 1);
            in = (in << 1) | sample(miso);
            tick();

            drive(sck, 0);
        }

        put(in);
    }
}
