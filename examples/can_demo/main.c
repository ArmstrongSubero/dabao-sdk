/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * BIO CAN sender
 * Sends 2017 Corolla speed and engine speed frames at 500 kbit/s
 *
 * Wiring
 *   PB4 (BIO4) --> transceiver CTX
 *   PB5 (BIO5) <-- transceiver CRX
 *   PB14 (TX)  --> USB serial RX
 */

#include "bao.h"
#include "hardware/bio_can.h"

#define CAN_TX_PIN      4u
#define CAN_RX_PIN      5u
#define CAN_BITRATE     500000u

static uint8_t toyota_checksum(uint32_t id, const uint8_t *d, uint32_t len)
{
    uint32_t s = len + (id & 0xFFu) + (id >> 8);
    uint32_t i;

    for (i = 0; i + 1u < len; i++) {
        s += d[i];
    }
    return (uint8_t)s;
}

static uint32_t send_speed(uint32_t kmh_x100)
{
    uint8_t d[8] = { 0 };

    d[5] = (uint8_t)(kmh_x100 >> 8);
    d[6] = (uint8_t)kmh_x100;
    d[7] = toyota_checksum(0x0B4u, d, 8);
    return bio_can_send(0x0B4u, d, 8);
}

static uint32_t send_rpm(uint32_t rpm)
{
    uint8_t d[8] = { 0 };
    uint32_t raw = (rpm * 32u) / 25u;

    d[0] = (uint8_t)(raw >> 8);
    d[1] = (uint8_t)raw;
    d[3] = 0x08u;
    d[7] = toyota_checksum(0x1C4u, d, 8);
    return bio_can_send(0x1C4u, d, 8);
}

int main(void)
{
    static const uint8_t probe[3] = { 0xFFu, 0x00u, 0xFFu };
    uint32_t n;

    bao_init();
    mini_printf("\r\nBIO CAN at %u bit/s\r\n", CAN_BITRATE);

    if (bio_can_init(CAN_TX_PIN, CAN_RX_PIN, CAN_BITRATE) != 0) {
        mini_printf("bad bit rate\r\n");
        while (1) {
        }
    }

    mini_printf("probe  status %u\r\n", bio_can_send(0x7FFu, probe, 3));
    mini_printf("empty  status %u\r\n", bio_can_send(0x000u, probe, 0));

    for (n = 0; n < 3u; n++) {
        mini_printf("speed  status %u\r\n", send_speed(6000u + 100u * n));
        mini_printf("rpm    status %u\r\n", send_rpm(2000u + 500u * n));
    }

    mini_printf("done\r\n");
    while (1) {
    }
}
