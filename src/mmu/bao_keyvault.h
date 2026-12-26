/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Key vault, a P-256 key the program can use but not read
 * Kept in the last 4 KB page of storage, 0x603D9000 to 0x603DA000.
 * Machine mode code can still read it, so keep that small and signed.
 */

#ifndef BAO_KEYVAULT_H
#define BAO_KEYVAULT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KEYVAULT_BASE        0x603D9000u
#define KEYVAULT_END         0x603DA000u

#define KEYVAULT_OK           0
#define KEYVAULT_EMPTY        1     /* keyvault_status: no key yet          */
#define KEYVAULT_ERR_EXISTS  (-1)   /* keyvault_generate: a key is there    */
#define KEYVAULT_ERR_NOKEY   (-2)   /* no key, or the record is damaged      */
#define KEYVAULT_ERR_HW      (-3)   /* TRNG, PKE or RRAM call failed         */
#define KEYVAULT_ERR_ARG     (-4)

#define KEYVAULT_DESTROY_MAGIC  0x44455354u   /* "DEST" */

/*
 * KEYVAULT_OK, KEYVAULT_EMPTY if there is no key yet, or
 * KEYVAULT_ERR_NOKEY if the record is damaged
 */
int keyvault_status(void);

/* Make the key once. Returns KEYVAULT_ERR_EXISTS if there is one. */
int keyvault_generate(void);

/* The public key, x then y, 32 bytes each, big endian. */
int keyvault_public_key(uint8_t pub[64]);

/* ECDSA P-256 signature of a 32 byte hash, r then s */
int keyvault_sign_hash(const uint8_t hash[32], uint8_t sig[64]);

/* Erase the key, magic must be KEYVAULT_DESTROY_MAGIC */
int keyvault_destroy(uint32_t magic);

#ifdef __cplusplus
}
#endif

#endif
