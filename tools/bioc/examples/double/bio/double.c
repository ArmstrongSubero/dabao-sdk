/*
 * double.c: doubles each word from FIFO 0 into FIFO 1
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 */

#include "biocore.h"

void main(void)
{
    for (;;) {
        uint32_t value = fifo_read(0);

        fifo_write(1, value + value);
    }
}
