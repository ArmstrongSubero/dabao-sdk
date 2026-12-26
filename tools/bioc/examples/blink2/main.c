/*
 * main.c: two functions blinking two pins, each on its own BIO core
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Run python bioc.py main.c before building, then flash as usual.
 */

#include "bao.h"
#include "biorun.h"

void blink(void);
void blink2(void);

int main(void)
{
    bao_init();

    bio_run(blink, 0);
    bio_run(blink2, 1);

    mini_printf("blink on core 0, blink2 on core 1\r\n");

    while (1) {
    }
}

void blink(void)
{
    while (1) {
        high(2);
        pause(100);

        low(2);
        pause(100);
    }
}

void blink2(void)
{
    while (1) {
        high(3);
        pause(223);

        low(3);
        pause(223);
    }
}
