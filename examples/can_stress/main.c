/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * BIO CAN stress test, flash it on two boards
 *
 *   PB1 to ground   sends id 0x100 every millisecond
 *   PB1 open        sends id 0x200 back to back
 *   PB2 to ground   listens only
 *
 * Wiring
 *   PB4 (BIO4) --> transceiver CTX
 *   PB5 (BIO5) <-- transceiver CRX
 *   PB14 (TX)  --> USB serial RX
 */

#include "bao.h"
#include "hardware/gpio.h"
#include "hardware/bio_can.h"

#define CAN_TX_PIN      4u
#define CAN_RX_PIN      5u
#define CAN_BITRATE     500000u

int main(void)
{
    bio_can_frame_t f;
    uint8_t data[4];
    uint32_t id;
    uint32_t count = 0;
    uint32_t sent = 0;
    uint32_t failed = 0;
    uint32_t received = 0;
    uint32_t gaps = 0;
    uint32_t expect = 0;
    uint32_t have = 0;
    uint32_t quiet;
    uint64_t next_print;
    uint64_t next_send;

    bao_init();
    gpio_init(GPIO_PORT_B, 1);
    gpio_set_dir(GPIO_PORT_B, 1, false);
    gpio_pull_up(GPIO_PORT_B, 1);
    gpio_init(GPIO_PORT_B, 2);
    gpio_set_dir(GPIO_PORT_B, 2, false);
    gpio_pull_up(GPIO_PORT_B, 2);
    id = gpio_get(GPIO_PORT_B, 1) ? 0x200u : 0x100u;
    quiet = gpio_get(GPIO_PORT_B, 2) ? 0u : 1u;

    mini_printf("\r\nBIO CAN stress, identifier 0x%03x\r\n", id);
    bio_can_init(CAN_TX_PIN, CAN_RX_PIN, CAN_BITRATE);
    next_print = millis() + 200u;
    next_send = millis();

    while (1) {
        while (bio_can_receive(&f)) {
            uint32_t n = ((uint32_t)f.data[0] << 24)
                         | ((uint32_t)f.data[1] << 16)
                         | ((uint32_t)f.data[2] << 8) | f.data[3];

            if (have && n != expect) {
                gaps++;
            }
            have = 1;
            expect = n + 1u;
            received++;
        }

        if (!quiet && (id == 0x200u || millis() >= next_send)) {
            next_send += 1u;
            data[0] = (uint8_t)(count >> 24);
            data[1] = (uint8_t)(count >> 16);
            data[2] = (uint8_t)(count >> 8);
            data[3] = (uint8_t)count;
            if (bio_can_send(id, data, 4) == BIO_CAN_OK) {
                sent++;
                count++;
            } else {
                failed++;
            }
        }

        if (millis() >= next_print) {
            next_print += 200u;
            mini_printf("sent %u failed %u again %u lost arb %u"
                        " received %u gaps %u\r\n",
                        sent, failed, bio_can_retries, bio_can_arb_lost,
                        received, gaps);
        }
    }
}
