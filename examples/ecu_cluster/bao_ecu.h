/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Frames and message authentication shared by the Bao ECU nodes
 *
 * Vehicle frames follow opendbc for the 2017 Corolla.
 *   ENGINE_STATUS 0x3A0  data, counter byte and four CMAC bytes
 *   ENGINE_SYNC   0x3A1  whole counter, answers ENGINE_ASK
 *   ENGINE_ASK    0x3A2  random number from the receiver
 *   ENGINE_GROUP  0x3A3  CMAC over the seven vehicle frames
 * KeyM.h agrees on the key.
 */

#ifndef BAO_ECU_H
#define BAO_ECU_H

#include "bao.h"
#include "hardware/aes.h"

#define ECU_ID_WHEELS       0x0AAu
#define ECU_ID_SPEED        0x0B4u
#define ECU_ID_RPM          0x1C4u
#define ECU_ID_BRAKE        0x1D3u
#define ECU_ID_UI_SPEED     0x610u
#define ECU_ID_ODO          0x611u
#define ECU_ID_BODY         0x620u
#define ECU_ID_STATUS       0x3A0u
#define ECU_ID_SYNC         0x3A1u
#define ECU_ID_ASK          0x3A2u
#define ECU_ID_GROUP        0x3A3u

#define ECU_GROUP_PDUS      7u
#define ECU_GROUP_BYTES     (ECU_GROUP_PDUS * 8u)

#define ECU_STATUS_CHECK_ENGINE 0x01u
#define ECU_STATUS_OVERHEAT     0x02u

/* The MAC key. Agreed between the two nodes by KeyM, in RAM only. */
static uint8_t ecu_key[16];
static uint32_t ecu_key_ready;

static inline uint8_t ecu_toyota_checksum(uint32_t id, const uint8_t *d,
                                          uint32_t len)
{
    uint32_t s = len + (id & 0xFFu) + (id >> 8);
    uint32_t i;

    for (i = 0; i + 1u < len; i++) {
        s += d[i];
    }
    return (uint8_t)s;
}

static inline void ecu_cmac_double(uint8_t *b)
{
    uint32_t carry = b[0] >> 7;
    uint32_t i;

    for (i = 0; i < 15u; i++) {
        b[i] = (uint8_t)((b[i] << 1) | (b[i + 1u] >> 7));
    }
    b[15] = (uint8_t)(b[15] << 1);
    if (carry) {
        b[15] ^= 0x87u;
    }
}

/* AES128 CMAC (RFC 4493) of a message of any length. */
static inline int ecu_cmac(const uint8_t key[16], const uint8_t *msg,
                           uint32_t len, uint8_t mac[16])
{
    uint8_t k[16] = { 0 };
    uint8_t x[16] = { 0 };
    uint32_t last;
    uint32_t i;

    if (aes_set_key(key, AES_KEY_128) != 0) {
        return -1;
    }
    if (aes_encrypt(k, k, 16) != 0) {
        return -1;
    }
    ecu_cmac_double(k);

    while (len > 16u) {
        for (i = 0; i < 16u; i++) {
            x[i] ^= msg[i];
        }
        if (aes_encrypt(x, x, 16) != 0) {
            return -1;
        }
        msg += 16;
        len -= 16u;
    }

    last = len;
    for (i = 0; i < last; i++) {
        x[i] ^= msg[i];
    }
    if (last < 16u) {
        x[last] ^= 0x80u;
        ecu_cmac_double(k);
    }
    for (i = 0; i < 16u; i++) {
        x[i] ^= k[i];
    }
    return aes_encrypt(x, mac, 16);
}

/* The eight MAC bytes of a group frame. */
static inline int ecu_group_mac(uint32_t fresh, const uint8_t *snapshot,
                                uint8_t mac8[8])
{
    uint8_t msg[6u + ECU_GROUP_BYTES];
    uint8_t mac[16];
    uint32_t i;

    msg[0] = (uint8_t)(ECU_ID_GROUP >> 8);
    msg[1] = (uint8_t)ECU_ID_GROUP;
    msg[2] = (uint8_t)(fresh >> 24);
    msg[3] = (uint8_t)(fresh >> 16);
    msg[4] = (uint8_t)(fresh >> 8);
    msg[5] = (uint8_t)fresh;
    for (i = 0; i < ECU_GROUP_BYTES; i++) {
        msg[6u + i] = snapshot[i];
    }
    if (ecu_cmac(ecu_key, msg, sizeof(msg), mac) != 0) {
        return -1;
    }
    for (i = 0; i < 8u; i++) {
        mac8[i] = mac[i];
    }
    return 0;
}

static inline int ecu_status_mac(uint32_t id, const uint8_t d[3],
                                 uint32_t fresh, uint8_t mac4[4])
{
    uint8_t msg[9];
    uint8_t mac[16];
    uint32_t i;

    msg[0] = (uint8_t)(id >> 8);
    msg[1] = (uint8_t)id;
    msg[2] = d[0];
    msg[3] = d[1];
    msg[4] = d[2];
    msg[5] = (uint8_t)(fresh >> 24);
    msg[6] = (uint8_t)(fresh >> 16);
    msg[7] = (uint8_t)(fresh >> 8);
    msg[8] = (uint8_t)fresh;

    if (ecu_cmac(ecu_key, msg, 9, mac) != 0) {
        return -1;
    }
    for (i = 0; i < 4u; i++) {
        mac4[i] = mac[i];
    }
    return 0;
}

/* Builds the eight bytes of an authenticated status frame. */
static inline int ecu_status_pack(uint8_t out[8], uint8_t flags,
                                  uint8_t coolant, uint8_t gear,
                                  uint32_t fresh)
{
    out[0] = flags;
    out[1] = coolant;
    out[2] = gear;
    out[3] = (uint8_t)fresh;
    return ecu_status_mac(ECU_ID_STATUS, out, fresh, &out[4]);
}

/* Check a status frame. Returns 1 and moves *last on when it is good. */
static inline int ecu_status_check(const uint8_t in[8], uint32_t *last)
{
    uint32_t fresh = (*last & 0xFFFFFF00u) | in[3];
    uint8_t mac4[4];
    uint32_t i, diff = 0;

    if (fresh <= *last) {
        fresh += 0x100u;
    }
    if (ecu_status_mac(ECU_ID_STATUS, in, fresh, mac4) != 0) {
        return 0;
    }
    for (i = 0; i < 4u; i++) {
        diff |= (uint32_t)(mac4[i] ^ in[4u + i]);
    }
    if (diff != 0u) {
        return 0;
    }
    *last = fresh;
    return 1;
}

static inline int ecu_sync_mac(uint32_t fresh, uint32_t nonce,
                               uint8_t mac4[4])
{
    uint8_t msg[10];
    uint8_t mac[16];
    uint32_t i;

    msg[0] = (uint8_t)(ECU_ID_SYNC >> 8);
    msg[1] = (uint8_t)ECU_ID_SYNC;
    for (i = 0; i < 4u; i++) {
        msg[2u + i] = (uint8_t)(fresh >> (24u - 8u * i));
        msg[6u + i] = (uint8_t)(nonce >> (24u - 8u * i));
    }
    if (ecu_cmac(ecu_key, msg, 10, mac) != 0) {
        return -1;
    }
    for (i = 0; i < 4u; i++) {
        mac4[i] = mac[i];
    }
    return 0;
}

/* Builds the answer to a question that carried `nonce`. */
static inline int ecu_sync_pack(uint8_t out[8], uint32_t fresh,
                                uint32_t nonce)
{
    uint32_t i;

    for (i = 0; i < 4u; i++) {
        out[i] = (uint8_t)(fresh >> (24u - 8u * i));
    }
    return ecu_sync_mac(fresh, nonce, &out[4]);
}

/* Check a sync answer. Returns 1 and sets *last when it is good. */
static inline int ecu_sync_check(const uint8_t in[8], uint32_t nonce,
                                 uint32_t *last)
{
    uint32_t fresh = 0, i, diff = 0;
    uint8_t mac4[4];

    for (i = 0; i < 4u; i++) {
        fresh = (fresh << 8) | in[i];
    }
    if (ecu_sync_mac(fresh, nonce, mac4) != 0) {
        return 0;
    }
    for (i = 0; i < 4u; i++) {
        diff |= (uint32_t)(mac4[i] ^ in[4u + i]);
    }
    if (diff != 0u) {
        return 0;
    }
    *last = fresh;
    return 1;
}

#endif
