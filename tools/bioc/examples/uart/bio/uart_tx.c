/*
 * uart_tx.c: serial transmitter, 8 data bits, one bit per quantum
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * FIFO 0 from the host: the pin mask once, then one byte per word.
 */

#include "biocore.h"

void main(void)
{
    uint32_t pin = fifo_read(0);

    pins_mask(pin);
    pins_high(pin);
    pins_output(pin);

    for (;;) {
        uint32_t frame = ((fifo_read(0) & 0xFFu) << 1) | 0x200u;
        uint32_t i;

        for (i = 0; i < 10u; i++) {
            wait_quantum();

            if (frame & 1u) {
                pins_high(pin);
            } else {
                pins_low(pin);
            }

            frame >>= 1;
        }
    }
}
