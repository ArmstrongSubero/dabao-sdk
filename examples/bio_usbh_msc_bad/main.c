/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB flash drive error recovery test
 * Makes four Bulk Only mistakes and checks the driver recovers
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"

static uint8_t buf[512];

void bio_usbh_delay_us(uint32_t us) {
    delay_us(us);
}

static uint32_t fnv(const uint8_t *p, uint32_t n) {
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < n; i++) {
        h = (h ^ p[i]) * 16777619u;
    }
    return h;
}

// A TEST UNIT READY command block with the given tag.
static void tur_cbw(uint8_t *c, uint32_t tag) {
    for (int i = 0; i < 31; i++) {
        c[i] = 0;
    }
    c[0] = 0x55; c[1] = 0x53; c[2] = 0x42; c[3] = 0x43;
    c[4] = (uint8_t)tag; c[5] = (uint8_t)(tag >> 8);
    c[6] = (uint8_t)(tag >> 16); c[7] = (uint8_t)(tag >> 24);
    c[14] = 6;
}

// Reads a status block, 13 bytes; returns its status byte or the error.
static int csw(bio_usbh_msc_t *m) {
    uint8_t s[13];
    int n = bio_usbh_bulk_in(m->addr, m->ep_in, &m->toggle_in, s, 13);
    return n == 13 ? s[12] : (n < 0 ? n : -100 - n);
}

int main(void) {
    bio_usbh_msc_t m;
    uint8_t c[31];
    int r;

    bao_init();
    (void)cycles_per_us();
    mini_printf("\r\nbio_usbh_msc_bad\r\n");
    if (bio_init(700000000u) != 0 || bio_usbh_init(11, 12) != 0) {
        mini_printf("init failed\r\n");
        return 1;
    }
    for (;;) {
        r = bio_usbh_msc_attach(&m);
        if (r == 0) {
            break;
        }
        mini_printf("attach: %d\r\n", r);
        delay_ms(50);
    }
    mini_printf("capacity: %u blocks\r\n", bio_usbh_msc_block_count(&m));

    static const uint8_t tur[6] = { 0, 0, 0, 0, 0, 0 };
    r = bio_usbh_msc_command(&m, tur, 6, 1, buf, 8);
    mini_printf("1 length: %d, resets %u\r\n", r, m.resets);

    tur_cbw(c, m.tag);
    r = bio_usbh_bulk_out(m.addr, m.ep_out, &m.toggle_out, c, 31);
    mini_printf("2 same tag: %d, status %d\r\n", r, csw(&m));

    int wrong = m.toggle_out ^ 1;
    tur_cbw(c, ++m.tag);
    r = bio_usbh_bulk_out(m.addr, m.ep_out, &wrong, c, 31);
    mini_printf("3 old toggle: %d\r\n", r);
    r = bio_usbh_msc_test_unit_ready(&m);
    mini_printf("3 next command: %d\r\n", r);

    tur_cbw(c, ++m.tag);
    r = bio_usbh_bulk_out(m.addr, m.ep_out, &m.toggle_out, c, 30);
    mini_printf("4 short block: %d, status %d\r\n", r, csw(&m));
    r = bio_usbh_msc_reset(&m);
    mini_printf("4 reset recovery: %d\r\n", r);

    r = bio_usbh_msc_read(&m, 0, 1, buf);
    mini_printf("block 0: %d %08x\r\n", r, fnv(buf, 512));
    mini_printf("bot: resets %u retries %u stalls %u\r\n", m.resets, m.retries, m.stalls);
    mini_printf("done\r\n");
    for (;;) {
        delay_ms(100);
    }
}
