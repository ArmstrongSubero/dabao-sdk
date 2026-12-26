/*
 * uart_rx.c: serial receiver, 8 data bits, timed from the start edge
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * FIFO 3 from the host, once: the pin mask, then clocks per bit.
 * FIFO 1 to the host: one byte per word, for each good stop bit.
 */

#include "biocore.h"

void main(void)
{
    uint32_t pin = fifo_read(3);
    uint32_t bit = fifo_read(3);

    for (;;) {
        uint32_t value = 0;
        uint32_t when;
        uint32_t i;

        while (!(pins_read() & pin)) {
        }

        while (pins_read() & pin) {
        }

        when = clock_count() + bit + (bit >> 1);

        for (i = 0; i < 8u; i++) {
            wait_clock(when);

            if (pins_read() & pin) {
                value |= 1u << i;
            }

            when += bit;
        }

        wait_clock(when);

        if (pins_read() & pin) {
            fifo_write(1, value);
        }
    }
}
