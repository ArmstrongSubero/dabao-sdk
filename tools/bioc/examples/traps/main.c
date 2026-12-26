/*
 * main.c: runs the same arithmetic on a BIO core and on the main CPU
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * The quantum is set slow and FIFO 2 is left empty, so code the core
 * misreads shows up as a late or missing answer.
 */

#include "bao.h"
#include "hardware/bio.h"
#include "traps_fn.h"

#ifdef TRAPS_RAW
#include "bio_traps_raw.h"
#define PROGRAM       bio_traps_raw
#define PROGRAM_WORDS BIO_TRAPS_RAW_WORDS
#else
#include "bio_traps.h"
#define PROGRAM       bio_traps
#define PROGRAM_WORDS BIO_TRAPS_WORDS
#endif

#define SEEDS      8u
#define WAIT_MS    200u

int main(void)
{
    uint32_t i;
    uint32_t good = 0;
    uint32_t late = 0;

    bao_init();
    bio_init(FCLK_HZ);
    bio_load_code_words(1, PROGRAM, PROGRAM_WORDS);
    bio_set_target_freq(1, 20000u);
    bio_start_cores(0x2);

    for (i = 0; i < SEEDS; i++) {
        uint32_t seed = 0x1234567u * (i + 1u);
        uint32_t want = traps_mix(seed);
        uint32_t waited = 0;
        uint32_t t0;

        bio_push_fifo0(seed);
        t0 = (uint32_t)millis();

        while (bio_fifo_level(1) == 0u && waited < WAIT_MS) {
            waited = (uint32_t)millis() - t0;
        }

        if (bio_fifo_level(1) == 0u) {
            mini_printf("seed %u: no answer\r\n", i);
            late++;
            continue;
        }

        if (bio_pop_fifo1() == want) {
            good++;
        }

        mini_printf("seed %u: %u ms\r\n", i, waited);
    }

    mini_printf("traps: %u of %u, %u missing\r\n", good, SEEDS, late);

    while (1) {
    }
}
