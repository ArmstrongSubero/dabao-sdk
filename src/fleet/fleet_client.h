/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bao Fleet device client, mutual TLS through the bridge on UART2
 *
 *   fleet_identity   makes the key on first use and gives the serial
 *   fleet_enroll     once, with the code from the server's admin
 *   fleet_check      gets a newer signed release into the staging slot
 *
 * Needs bao_mmu, bao_keyvault and bao_fleet files in the example's folder.
 */

#ifndef FLEET_CLIENT_H
#define FLEET_CLIENT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Where the client keeps its state in runtime storage RRAM. */
#define FLEET_STAGE_BASE     0x602C0000u   /* staged release, up to 1 MB    */
#define FLEET_STAGE_MAX      0x00100000u
#define FLEET_STATE_BASE     0x603C0000u   /* certificate and staged record */

#define FLEET_OK              0
#define FLEET_ERR_KEY        (-1)   /* key vault problem                     */
#define FLEET_ERR_LINK       (-2)   /* bridge or TCP problem                 */
#define FLEET_ERR_TLS        (-3)   /* handshake failed or server not trusted */
#define FLEET_ERR_REFUSED    (-4)   /* server answered with an error         */
#define FLEET_ERR_NOT_ENROLLED (-5)
#define FLEET_ERR_REPLY      (-6)   /* server reply malformed                */
#define FLEET_ERR_IMAGE      (-7)   /* release damaged, badly signed or old  */
#define FLEET_ERR_STORAGE    (-8)   /* RRAM write failed                     */

typedef struct {
    const char *host;               /* server name, checked against its certificate */
    uint16_t port;                  /* device port, 8443 */
    const uint8_t *root_ca;         /* fleet root CA, DER (fleet_ca.py header) */
    uint32_t root_ca_len;
    const uint8_t *release_pub;     /* 32 byte Ed25519 release key */
    uint32_t running_version;       /* release this firmware is */
} fleet_config_t;

typedef struct {
    uint32_t offered;               /* newest release on the server, 0 if none */
    uint32_t staged;                /* release now in the staging slot, 0 if none */
    int heartbeat;                  /* FLEET_OK when the heartbeat was accepted */
} fleet_result_t;

int fleet_init(const fleet_config_t *cfg);
int fleet_identity(char serial[17]);
int fleet_enrolled(void);
int fleet_enroll(const char *code);
int fleet_check(const char *status, fleet_result_t *res);

/* The last server answer or failure, as short text for the console. */
const char *fleet_last_error(void);

#ifdef __cplusplus
}
#endif

#endif
