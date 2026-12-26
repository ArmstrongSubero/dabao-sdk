/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB keyboard on the BIO, prints each report
 *
 * Wiring
 *   PB11 --> D+ and 10 k to GND
 *   PB12 --> D- and 10 k to GND
 *   5V and GND to the socket
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"

void bio_usbh_delay_us(uint32_t us) {
    delay_us(us);
}

int main(void) {
    bio_usbh_kbd_t kbd;
    uint8_t report[8];

    bao_init();
    (void)cycles_per_us();
    mini_printf("\r\nbio_usbh_kbd\r\n");
    if (bio_init(700000000u) != 0) {
        mini_printf("bio_init failed\r\n");
        return 1;
    }
    mini_printf("pull ups before start: PB11 %d, PB12 %d\r\n",
        (int)gpio_get_pull(GPIO_PORT_B, 11),
        (int)gpio_get_pull(GPIO_PORT_B, 12));
    if (bio_usbh_init(11, 12) != 0) {
        mini_printf("bio_usbh_init failed\r\n");
        return 1;
    }
    for (;;) {
        int r = bio_usbh_kbd_attach(&kbd);
        if (r == 0) {
            break;
        }
        mini_printf("attach: %d\r\n", r);
        delay_ms(50);
    }
    mini_printf("keyboard %x:%x address %u endpoint %u interval %u\r\n",
        kbd.vid, kbd.pid, kbd.addr, kbd.ep, kbd.interval);
    mini_printf("leds: %d\r\n", bio_usbh_kbd_set_leds(&kbd, 2));

    for (;;) {
        int nak;
        int n = bio_usbh_interrupt_in(kbd.addr, kbd.ep, &kbd.toggle, report, 8, &nak);
        if (n < 0) {
            mini_printf("poll error %d\r\n", n);
        } else if (!nak) {
            mini_printf("report %x %x %x\r\n", report[0], report[2], report[3]);
        }
        delay_ms(8);
    }
}
