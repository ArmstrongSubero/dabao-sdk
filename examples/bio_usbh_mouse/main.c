/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB mouse on the BIO, prints buttons and movement
 * Same wiring as bio_usbh_kbd
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"

void bio_usbh_delay_us(uint32_t us) {
    delay_us(us);
}

static const char *line_name(int s) {
    if (s == BIO_USBH_LINE_LOW) {
        return "D- high, D+ low (low speed device)";
    }
    if (s == BIO_USBH_LINE_FULL) {
        return "D+ high, D- low (full speed device)";
    }
    if (s == BIO_USBH_LINE_BOTH) {
        return "both high (not a USB state)";
    }
    if (s == BIO_USBH_LINE_NONE) {
        return "both low (nothing plugged in)";
    }
    return "core did not answer";
}

int main(void) {
    bio_usbh_kbd_t mouse;
    uint8_t report[8];

    bao_init();
    (void)cycles_per_us();
    mini_printf("\r\nbio_usbh_mouse\r\n");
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
        int tick = 0;
        for (;;) {
            int r = bio_usbh_mouse_attach(&mouse);
            if (r == 0) {
                break;
            }
            if (r != BIO_USBH_E_NODEVICE || (tick % 10) == 0) {
                bio_usbh_keepalive(0);
                delay_ms(2);
                int s = bio_usbh_line_state();
                mini_printf("attach %d, line %d: %s\r\n", r, s, line_name(s));
            }
            tick++;
            delay_ms(50);
        }
        mini_printf("mouse %x:%x address %u endpoint %u interval %u\r\n",
            mouse.vid, mouse.pid, mouse.addr, mouse.ep, mouse.interval);
        mini_printf("speed: %s\r\n", bio_usbh_speed() ? "full" : "low");

        int x = 0;
        int y = 0;
        int bad = 0;
        while (bad < 5) {
            int nak;
            int n = bio_usbh_interrupt_in(mouse.addr, mouse.ep, &mouse.toggle,
                report, 8, &nak);
            if (n < 0) {
                bad++;
                mini_printf("poll error %d\r\n", n);
            } else {
                bad = 0;
                if (!nak && n >= 3) {
                    int dx = (int8_t)report[1];
                    int dy = (int8_t)report[2];
                    x += dx;
                    y += dy;
                    mini_printf("L%u R%u M%u dx %d dy %d at %d,%d  raw",
                        report[0] & 1u,
                        (report[0] >> 1) & 1u,
                        (report[0] >> 2) & 1u,
                        dx, dy, x, y);
                    for (int i = 0; i < n && i < 8; i++) {
                        mini_printf(" %x", report[i]);
                    }
                    mini_printf("\r\n");
                }
            }
            delay_ms(8);
        }
        mini_printf("mouse gone, looking again\r\n");
    }
}
