/*
 * cores.c: an SPI master written out in C for one BIO core
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * The core function of code.py. Mode 0, most significant bit first.
 * Run python bioc.py code.py to build it into biocores.py.
 */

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
