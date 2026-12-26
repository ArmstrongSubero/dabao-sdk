/*
 * main.c: square wave from one BIO core, measured by another
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Both core programs are C. The wave is on PB2, 200 kHz, for a scope.
 */

#include "bao.h"
#include "hardware/bio.h"
#include "bio_square.h"
#include "bio_count.h"

#define WAVE_PIN     2u
#define QUANTUM_HZ   400000u
#define WINDOW_MS    1u

int main(void)
{
    uint32_t quantum;
    uint32_t count;

    bao_init();
    bio_init(FCLK_HZ);
    bio_load_code_words(0, bio_square, BIO_SQUARE_WORDS);
    bio_load_code_words(1, bio_count, BIO_COUNT_WORDS);
    bio_map_pin(WAVE_PIN);
    quantum = bio_set_target_freq(0, QUANTUM_HZ);
    bio_start_cores(0x3);

    bio_push_fifo0(1u << WAVE_PIN);
    bio_push_fifo3(1u << WAVE_PIN);
    delay_us(100);

    bio_push_fifo3(FCLK_HZ / 1000u * WINDOW_MS);

    while (bio_fifo_level(1) == 0u) {
    }

    count = bio_pop_fifo1();
    mini_printf("quantum %u Hz\r\n", quantum);
    mini_printf("square: %u edges in %u ms, %u Hz\r\n", count, WINDOW_MS,
                count * 1000u / WINDOW_MS);

    while (1) {
    }
}
