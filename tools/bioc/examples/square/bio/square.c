/*
 * square.c: square wave on one pin, half the quantum frequency
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * FIFO 0 from the host, once: the pin mask.
 */

#include "biocore.h"

void main(void)
{
    uint32_t pin = fifo_read(0);

    pins_mask(pin);
    pins_output(pin);

    for (;;) {
        pins_high(pin);
        wait_quantum();

        pins_low(pin);
        wait_quantum();
    }
}
