/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * BIO CAN listener, prints each frame and acknowledges it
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

int main(void)
{
    bio_can_frame_t f;
    uint32_t i;

    bao_init();
    mini_printf("\r\nBIO CAN listener\r\n");
    bio_can_init(CAN_TX_PIN, CAN_RX_PIN, CAN_BITRATE);

    while (1) {
        if (bio_can_receive(&f)) {
            mini_printf("rx %03x %u", f.id, f.dlc);
            for (i = 0; i < f.dlc; i++) {
                mini_printf(" %02x", f.data[i]);
            }
            mini_printf("\r\n");
        }
    }
}
