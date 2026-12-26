/*
 * main.c: a servo pulse from one BIO core, its width set by a variable
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * servo_us is shared, so writing it on the main CPU changes the pulse
 * on PB2 at the next 20 ms frame. Core 1 measures the pulse on the same
 * pin. Run python bioc.py main.c before building.
 */

#include "bao.h"
#include "biorun.h"

#define SERVO_PIN  2

BIO_SHARED(uint32_t, servo_us);

void servo(uint32_t pin);
void measure(uint32_t pin);

int main(void)
{
    uint32_t first;
    uint32_t second;

    bao_init();

    servo_us = 1500;
    bio_run(servo, 0, SERVO_PIN);
    bio_run(measure, 1, SERVO_PIN);

    first = bio_get(1) / 700u;

    servo_us = 1000;
    (void)bio_get(1);
    second = bio_get(1) / 700u;

    mini_printf("servo: %u us then %u us\r\n", first, second);

    while (1) {
    }
}

void servo(uint32_t pin)
{
    uint32_t frame = mark();

    while (1) {
        pulse(pin, BIO_US(servo_us));

        until(frame, BIO_MS(20));
        frame += BIO_MS(20);
    }
}

void measure(uint32_t pin)
{
    while (1) {
        put(width(pin, 1));
    }
}
