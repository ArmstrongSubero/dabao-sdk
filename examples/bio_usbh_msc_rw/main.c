/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB flash drive block test
 * Overwrites 256 blocks near the end of the drive
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"

#define CHUNK       32u                 /* blocks per call */
#define READ_N      256u
#define WRITE_N     256u

static uint8_t buf[CHUNK * 512u];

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

static uint8_t pattern(uint32_t block, uint32_t i) {
    return (uint8_t)(block * 31u + i * 7u + (i >> 5));
}

// bytes in ms as KB (1024 bytes) per second
static uint32_t kbps(uint32_t bytes, uint32_t ms) {
    return ms ? (uint32_t)((uint64_t)bytes * 1000u / 1024u / ms) : 0;
}

int main(void) {
    bio_usbh_msc_t m;
    int r;

    bao_init();
    (void)cycles_per_us();
    mini_printf("\r\nbio_usbh_msc_rw\r\n");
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
    mini_printf("drive %x:%x endpoints %u in %u out, packets %u\r\n",
        m.vid, m.pid, m.ep_in, m.ep_out, m.mps_in);
    mini_printf("inquiry: %s %s %s\r\n", m.vendor, m.product, m.revision);
    mini_printf("capacity: %u blocks of %u\r\n", bio_usbh_msc_block_count(&m), bio_usbh_msc_block_size(&m));

    uint32_t t0 = (uint32_t)millis();
    for (uint32_t b = 0; b < READ_N; b += CHUNK) {
        r = bio_usbh_msc_read(&m, b, CHUNK, buf);
        if (r != 0) {
            mini_printf("read %u: error %d\r\n", b, r);
            return 1;
        }
        mini_printf("read %u: %08x\r\n", b, fnv(buf, sizeof(buf)));
    }
    uint32_t ms = (uint32_t)millis() - t0;
    mini_printf("read %u blocks in %u ms, %u KB/s\r\n", READ_N, ms, kbps(READ_N * 512u, ms));

    uint32_t base = bio_usbh_msc_block_count(&m) - 2u * WRITE_N;
    t0 = (uint32_t)millis();
    for (uint32_t b = 0; b < WRITE_N; b += CHUNK) {
        for (uint32_t i = 0; i < sizeof(buf); i++) {
            buf[i] = pattern(base + b + i / 512u, i % 512u);
        }
        r = bio_usbh_msc_write(&m, base + b, CHUNK, buf);
        if (r != 0) {
            mini_printf("write %u: error %d\r\n", base + b, r);
            return 1;
        }
    }
    ms = (uint32_t)millis() - t0;
    mini_printf("wrote %u blocks at %u in %u ms, %u KB/s\r\n", WRITE_N, base, ms, kbps(WRITE_N * 512u, ms));

    uint32_t bad = 0;
    for (uint32_t b = 0; b < WRITE_N; b += CHUNK) {
        r = bio_usbh_msc_read(&m, base + b, CHUNK, buf);
        if (r != 0) {
            mini_printf("read back %u: error %d\r\n", base + b, r);
            return 1;
        }
        for (uint32_t i = 0; i < sizeof(buf); i++) {
            bad += buf[i] != pattern(base + b + i / 512u, i % 512u);
        }
    }
    mini_printf("verify: %u bad bytes\r\n", bad);

    r = bio_usbh_msc_read(&m, bio_usbh_msc_block_count(&m), 1, buf);
    mini_printf("past end: %d sense %x %x\r\n", r, m.sense_key, m.asc);
    r = bio_usbh_msc_read(&m, 0, 1, buf);
    mini_printf("block 0 again: %d %08x\r\n", r, fnv(buf, 512));

    const bio_usbh_stats_t *st = bio_usbh_stats();
    mini_printf("host: transactions %u timeouts %u naks %u crc %u bad %u retries %u\r\n",
        st->transactions, st->timeouts, st->naks, st->crc_errors, st->bad_packets, st->retries);
    mini_printf("bot: resets %u retries %u stalls %u\r\n", m.resets, m.retries, m.stalls);
    mini_printf("done\r\n");
    for (;;) {
        delay_ms(100);
    }
}
