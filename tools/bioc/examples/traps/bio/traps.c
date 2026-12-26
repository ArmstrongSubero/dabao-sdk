/*
 * traps.c: runs traps_mix on a BIO core
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 */

#include "biocore.h"
#include "../traps_fn.h"

void main(void)
{
    for (;;) {
        fifo_write(1, traps_mix(fifo_read(0)));
    }
}
