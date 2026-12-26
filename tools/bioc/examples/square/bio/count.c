/*
 * count.c: counts rising edges on a pin over a window of clocks
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * FIFO 3 from the host: the pin mask once, then a window length in
 * clocks for each measurement. FIFO 1 to the host: the count.
 */

#include "biocore.h"

void main(void)
{
    uint32_t pin = fifo_read(3);

    for (;;) {
        uint32_t window = fifo_read(3);
        uint32_t end = clock_count() + window;
        uint32_t last = pins_read() & pin;
        uint32_t count = 0;

        while ((int32_t)((clock_count() - end) << 2) < 0) {
            uint32_t now = pins_read() & pin;

            if (now && !last) {
                count++;
            }

            last = now;
        }

        fifo_write(1, count);
    }
}
