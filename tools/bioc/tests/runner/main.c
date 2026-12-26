/*
 * main.c: runs one BIO core program for the bioc tests
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Runs in baoemu under tests/fuzz_core.py. The host fills biotool_job
 * and sets go. The runner then loads the program through the SDK BIO
 * driver, starts the core, feeds the push list into a FIFO and prints
 * every word that arrives on the FIFOs it was asked to read.
 */

#include "bao.h"
#include "hardware/bio.h"

#define PUSH_MAX 64

typedef struct {
    uint32_t go;
    uint32_t core;
    uint32_t words;
    uint32_t div_int;
    uint32_t div_frac;
    uint32_t pin_mask;
    uint32_t read_mask;
    uint32_t push_fifo;
    uint32_t push_count;
    uint32_t push[PUSH_MAX];
    uint32_t program[BIO_IMEM_WORDS];
} job_t;

volatile job_t biotool_job;

static uint32_t program[BIO_IMEM_WORDS];

int main(void)
{
    uint32_t i, sent = 0, trapped = 0;

    bao_init();
    mini_printf("READY\r\n");
    while (!biotool_job.go) { }

    uint32_t core = biotool_job.core & 3;
    uint32_t words = biotool_job.words;
    for (i = 0; i < words; i++)
        program[i] = biotool_job.program[i];

    if (bio_init(FCLK_HZ) != 0) {
        mini_printf("ERR init\r\n");
        while (1) { }
    }
    if (bio_load_code_words(core, program, words) != 0) {
        mini_printf("ERR load\r\n");
        while (1) { }
    }
    bio_set_divider(core, (uint16_t)biotool_job.div_int, (uint8_t)biotool_job.div_frac);
    bio_map_pins_mask(biotool_job.pin_mask);
    bio_start_cores(1u << core);
    mini_printf("START\r\n");

    while (1) {
        if (sent < biotool_job.push_count && !bio_fifo_full(biotool_job.push_fifo)) {
            bio_fifo_push(biotool_job.push_fifo, biotool_job.push[sent]);
            sent++;
        }
        for (i = 0; i < 4; i++) {
            if ((biotool_job.read_mask & (1u << i)) && bio_fifo_level(i) > 0)
                mini_printf("F%u %08x\r\n", i, bio_fifo_pop(i));
        }
        if (!trapped && bio_core_trapped(core)) {
            trapped = 1;
            mini_printf("TRAP %03x\r\n", bio_core_pc(core));
        }
    }
}
