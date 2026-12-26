/*
 * main.c: runs double.c on BIO core 1 and checks its answers
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 */

#include "bao.h"
#include "hardware/bio.h"
#include "bio_double.h"

int main(void)
{
    uint32_t i;
    uint32_t good = 0;

    bao_init();
    bio_init(FCLK_HZ);
    bio_load_code_words(1, bio_double, BIO_DOUBLE_WORDS);
    bio_start_cores(0x2);

    for (i = 1; i <= 5; i++) {
        uint32_t back;

        bio_push_fifo0(i * 7u);

        while (bio_fifo_level(1) == 0u) {
        }

        back = bio_pop_fifo1();
        mini_printf("%u in, %u out\r\n", i * 7u, back);

        if (back == i * 14u) {
            good++;
        }
    }

    mini_printf("double: %u of 5\r\n", good);

    while (1) {
    }
}
