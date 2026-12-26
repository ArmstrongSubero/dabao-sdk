/*
 * main.c: a serial port made of two C programs on two BIO cores
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Core 0 sends on PB2 and core 1 listens on the same pin, so the text
 * that comes back is the text that went out. PB2 at 115200 baud can be
 * watched with a serial adapter.
 */

#include "bao.h"
#include "hardware/bio.h"
#include "bio_uart_tx.h"
#include "bio_uart_rx.h"

#define UART_PIN   2u
#define BAUD       115200u

static const char text[] = "Hello from C on the BIO";

int main(void)
{
    char back[sizeof(text)];
    uint32_t baud;
    uint32_t i;
    uint32_t good = 0;

    bao_init();
    bio_init(FCLK_HZ);
    bio_load_code_words(0, bio_uart_tx, BIO_UART_TX_WORDS);
    bio_load_code_words(1, bio_uart_rx, BIO_UART_RX_WORDS);
    bio_map_pin(UART_PIN);
    baud = bio_set_target_freq(0, BAUD);
    bio_start_cores(0x3);

    bio_push_fifo0(1u << UART_PIN);
    bio_push_fifo3(1u << UART_PIN);
    bio_push_fifo3(FCLK_HZ / baud);
    delay_us(200);

    for (i = 0; i < sizeof(text) - 1u; i++) {
        while (bio_fifo_full(0)) {
        }

        bio_push_fifo0((uint32_t)text[i]);

        while (bio_fifo_level(1) == 0u) {
        }

        back[i] = (char)bio_pop_fifo1();

        if (back[i] == text[i]) {
            good++;
        }
    }

    back[sizeof(text) - 1u] = 0;
    mini_printf("baud %u\r\n", baud);
    mini_printf("back: %s\r\n", back);
    mini_printf("uart: %u of %u\r\n", good, (uint32_t)(sizeof(text) - 1u));

    while (1) {
    }
}
