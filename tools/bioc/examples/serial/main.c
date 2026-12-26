/*
 * main.c: a serial port written out in C on two BIO cores
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Core 0 sends on PB2, one bit per tick. Core 1 listens on the same pin
 * and times itself from the start edge. Each byte it receives arrives on
 * the main CPU as an interrupt. Run python bioc.py main.c before building.
 */

#include "bao.h"
#include "biorun.h"

#define UART_PIN   2
#define BAUD       115200u

void uart_tx(uint32_t pin);
void uart_rx(uint32_t pin, uint32_t bit);

static const char text[] = "Hello from C on the BIO";
static char back[sizeof(text)];
static volatile uint32_t count;

static void got(uint32_t value)
{
    if (count < sizeof(text) - 1u) {
        back[count++] = (char)value;
    }
}

int main(void)
{
    uint32_t i;
    uint32_t good = 0;
    uint32_t start;

    bao_init();

    bio_on_result(1, got);
    bio_run_every(uart_tx, 0, BAUD, UART_PIN);
    bio_run(uart_rx, 1, UART_PIN, FCLK_HZ / BAUD);
    delay_us(300);

    for (i = 0; i < sizeof(text) - 1u; i++) {
        bio_put(0, (uint32_t)text[i]);
    }

    start = (uint32_t)millis();

    while (count < sizeof(text) - 1u && (uint32_t)millis() - start < 100u) {
    }

    for (i = 0; i < count; i++) {
        if (back[i] == text[i]) {
            good++;
        }
    }

    mini_printf("back: %s\r\n", back);
    mini_printf("serial: %u of %u\r\n", good, (uint32_t)(sizeof(text) - 1u));

    while (1) {
    }
}

void uart_tx(uint32_t pin)
{
    drive(pin, 1);

    while (1) {
        uint32_t frame = ((get() & 0xFFu) << 1) | 0x200u;
        uint32_t i;

        for (i = 0; i < 10u; i++) {
            tick();
            drive(pin, frame & 1u);
            frame >>= 1;
        }
    }
}

void uart_rx(uint32_t pin, uint32_t bit)
{
    while (1) {
        uint32_t value = 0;
        uint32_t start;
        uint32_t i;

        wait_fall(pin);
        start = mark();

        for (i = 0; i < 8u; i++) {
            until(start, bit + bit / 2u + i * bit);
            value |= sample(pin) << i;
        }

        until(start, 9u * bit + bit / 2u);

        if (sample(pin)) {
            put(value);
        }
    }
}
