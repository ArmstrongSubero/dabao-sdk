/*
 * fleet_link.c: TCP through a network bridge on UART2
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * The frame format is in fleet_link.h.
 */

#include <stdint.h>
#include "bao.h"
#include "hardware/uart.h"
#include "fleet_link.h"

#define LINK_UART      2u
#define SYNC           0xA5u
#define REPLY_MS       3000u
#define POLL_GAP_MS    5u

static uint8_t s_rx[FLEET_LINK_MAX_DATA + 8];

static void send_frame(uint8_t type, const uint8_t *p, uint32_t len)
{
    uint8_t hdr[4];
    uint8_t chk = type ^ (uint8_t)len ^ (uint8_t)(len >> 8);

    for (uint32_t i = 0; i < len; i++)
        chk ^= p[i];

    hdr[0] = SYNC;
    hdr[1] = type;
    hdr[2] = (uint8_t)len;
    hdr[3] = (uint8_t)(len >> 8);
    uart_write(LINK_UART, hdr, 4);
    if (len)
        uart_write(LINK_UART, p, len);
    uart_write(LINK_UART, &chk, 1);
}

static int get_byte(uint64_t deadline)
{
    while (!uart_is_readable(LINK_UART)) {
        if (millis() > deadline)
            return -1;
    }
    return (uint8_t)uart_getc(LINK_UART);
}

/* Wait for a reply. Returns its length or an error. */
static int get_reply(uint8_t type, uint32_t timeout_ms)
{
    uint64_t deadline = millis() + timeout_ms;
    int c;

    for (;;) {
        do {
            c = get_byte(deadline);
            if (c < 0)
                return FLEET_LINK_ERR_TIMEOUT;
        } while (c != SYNC);

        int t = get_byte(deadline);
        int lo = get_byte(deadline);
        int hi = get_byte(deadline);
        if (t < 0 || lo < 0 || hi < 0)
            return FLEET_LINK_ERR_TIMEOUT;

        uint32_t len = (uint32_t)lo | ((uint32_t)hi << 8);
        if (len > sizeof(s_rx))
            return FLEET_LINK_ERR_FRAME;

        uint8_t chk = (uint8_t)t ^ (uint8_t)lo ^ (uint8_t)hi;
        for (uint32_t i = 0; i < len; i++) {
            c = get_byte(deadline);
            if (c < 0)
                return FLEET_LINK_ERR_TIMEOUT;
            s_rx[i] = (uint8_t)c;
            chk ^= (uint8_t)c;
        }

        c = get_byte(deadline);
        if (c < 0)
            return FLEET_LINK_ERR_TIMEOUT;
        if ((uint8_t)c != chk)
            return FLEET_LINK_ERR_FRAME;
        if ((uint8_t)t == (uint8_t)(type | 0x80u))
            return (int)len;
    }
}

static int status_call(uint8_t type, const uint8_t *p, uint32_t len, uint32_t timeout_ms)
{
    send_frame(type, p, len);
    int n = get_reply(type, timeout_ms);
    if (n < 0)
        return n;
    if (n < 1 || s_rx[0] != 0)
        return FLEET_LINK_ERR_BRIDGE;
    return FLEET_LINK_OK;
}

void fleet_link_init(void)
{
    uart_init(LINK_UART, FLEET_LINK_BAUD);
}

int fleet_link_open(const char *host, uint16_t port)
{
    char req[96];
    uint32_t n = 0;
    char digits[6];
    int d = 0;

    while (host[n] && n < sizeof(req) - 8) {
        req[n] = host[n];
        n++;
    }
    req[n++] = ':';
    do {
        digits[d++] = (char)('0' + port % 10u);
        port /= 10u;
    } while (port);
    while (d)
        req[n++] = digits[--d];

    return status_call(0x01, (const uint8_t *)req, n, 15000u);
}

int fleet_link_send(const uint8_t *data, uint32_t len)
{
    while (len) {
        uint32_t chunk = len > FLEET_LINK_MAX_DATA ? FLEET_LINK_MAX_DATA : len;
        int rc = status_call(0x02, data, chunk, REPLY_MS);
        if (rc != FLEET_LINK_OK)
            return rc;
        data += chunk;
        len -= chunk;
    }
    return FLEET_LINK_OK;
}

int fleet_link_recv(uint8_t *buf, uint32_t max, uint32_t timeout_ms)
{
    uint64_t deadline = millis() + timeout_ms;
    uint8_t req[2];

    if (max > FLEET_LINK_MAX_DATA)
        max = FLEET_LINK_MAX_DATA;
    req[0] = (uint8_t)max;
    req[1] = (uint8_t)(max >> 8);

    for (;;) {
        send_frame(0x03, req, 2);
        int n = get_reply(0x03, REPLY_MS);
        if (n < 0)
            return n;
        if (n < 1)
            return FLEET_LINK_ERR_FRAME;
        if (s_rx[0] == 1 && n == 1)
            return FLEET_LINK_RECV_CLOSED;
        if (s_rx[0] > 1)
            return FLEET_LINK_ERR_BRIDGE;
        if (n > 1) {
            uint32_t got = (uint32_t)n - 1u;
            if (got > max)
                return FLEET_LINK_ERR_FRAME;
            for (uint32_t i = 0; i < got; i++)
                buf[i] = s_rx[1 + i];
            return (int)got;
        }
        if (millis() > deadline)
            return 0;
        delay_ms(POLL_GAP_MS);
    }
}

int fleet_link_close(void)
{
    return status_call(0x04, 0, 0, REPLY_MS);
}

int fleet_link_input(char *buf, uint32_t max)
{
    send_frame(0x05, 0, 0);
    int n = get_reply(0x05, REPLY_MS);
    if (n < 0)
        return n;
    if ((uint32_t)n > max)
        n = (int)max;
    for (int i = 0; i < n; i++)
        buf[i] = (char)s_rx[i];
    return n;
}
