/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * TCP through a network bridge on UART2
 * The bridge only sees TLS records. Console text shares the UART.
 *
 * Frame is 0xA5, type, length low, length high, payload, then the XOR of
 * type, length and payload.
 *   0x01 OPEN   "host:port"           0x81  status
 *   0x02 SEND   up to 1024 bytes      0x82  status
 *   0x03 RECV   max length (2 bytes)  0x83  status, then 0 to max bytes
 *   0x04 CLOSE                        0x84  status
 *   0x05 INPUT                        0x85  text typed on the bridge
 * Status 0 is ok. For RECV, 1 means the peer closed.
 */

#ifndef FLEET_LINK_H
#define FLEET_LINK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FLEET_LINK_BAUD        1000000u
#define FLEET_LINK_MAX_DATA    1024u

#define FLEET_LINK_OK           0
#define FLEET_LINK_ERR_TIMEOUT (-1)
#define FLEET_LINK_ERR_FRAME   (-2)
#define FLEET_LINK_ERR_BRIDGE  (-3)

void fleet_link_init(void);
int fleet_link_open(const char *host, uint16_t port);
int fleet_link_send(const uint8_t *data, uint32_t len);

/* Bytes received, 0 on a timeout, FLEET_LINK_RECV_CLOSED, or an error */
#define FLEET_LINK_RECV_CLOSED (-100)
int fleet_link_recv(uint8_t *buf, uint32_t max, uint32_t timeout_ms);

int fleet_link_close(void);

/* Up to max bytes typed on the bridge's console, 0 when none. */
int fleet_link_input(char *buf, uint32_t max);

#ifdef __cplusplus
}
#endif

#endif
