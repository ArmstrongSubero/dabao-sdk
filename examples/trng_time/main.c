/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * trng_time, time a TRNG request of 8 words
 */

#include "bao.h"
#include "hardware/trng.h"

static uint64_t cycles_now(void)
{
    uint32_t hi_a;
    uint32_t lo;
    uint32_t hi_b;

    do {
        __asm__ volatile ("csrr %0, " BAO_CSR_CYCLEH : "=r"(hi_a));
        __asm__ volatile ("csrr %0, " BAO_CSR_CYCLE  : "=r"(lo));
        __asm__ volatile ("csrr %0, " BAO_CSR_CYCLEH : "=r"(hi_b));
    } while (hi_a != hi_b);

    return ((uint64_t)hi_b << 32) | lo;
}

int main(void)
{
    uint32_t w[8];
    uint32_t least = 0xFFFFFFFFu;
    uint32_t most = 0;
    uint64_t sum = 0;

    bao_init();
    trng_init();

    mini_printf("\r\ntrng_time, trng_generate of 8 words\r\n");

    for (uint32_t r = 1; r <= 20; r++) {
        uint64_t t0 = cycles_now();
        int rc = trng_generate(w, 8);
        uint64_t t1 = cycles_now();
        uint32_t c = (uint32_t)(t1 - t0);

        if (c < least)
            least = c;
        if (c > most)
            most = c;
        sum += c;

        mini_printf("  run %u of 20, %u cycles, %u us, result %d\r\n",
                    r, c, c / cycles_per_us(), rc);
    }

    mini_printf("least %u, mean %u, most %u cycles\r\n",
                least, (uint32_t)(sum / 20), most);
    mini_printf("trng_time done\r\n");

    while (1) {
        delay_ms(1000);
    }

    return 0;
}
