/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * ECDSA on P-256, secp256k1 and P-384 (RFC 6979), and Ed25519 (RFC 8032)
 *
 * ECDSA values are big endian, ecdsa_key_size(curve) bytes for d, r, s, x
 * and y. A public key is x then y and a signature is r then s.
 * Ed25519 uses the byte strings of RFC 8032.
 * Secrets are wiped before a sign call returns. Not constant time.
 * Set the AES key again after any call here.
 */

#ifndef _HARDWARE_SIGN_H
#define _HARDWARE_SIGN_H

#include <stdint.h>
#include "hardware/pke.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SIGN_OK            0
#define SIGN_ERR_ARG     (-1)   /* NULL pointer, bad length or unsupported curve   */
#define SIGN_ERR_KEY     (-2)   /* private key out of range, or public key invalid */
#define SIGN_ERR_HW      (-3)   /* a PKE, ALU or SHA driver call failed            */
#define SIGN_BAD         (-4)   /* the signature does not verify                   */

/* Hash for the message and for the RFC 6979 HMAC DRBG */
typedef enum {
    SIGN_SHA256 = 0,
    SIGN_SHA512 = 1,
} sign_hash_t;

/* ECDSA. curve is PKE_SECP256R1 (P-256), PKE_SECP256K1 or PKE_SECP384R1. */

/* Bytes in d, r, s, x and y, 32 or 48. 0 for an unsupported curve. */
uint32_t ecdsa_key_size(pke_curve_t curve);

/* pub (2 * size bytes) = priv * G. The key must be in 1 to n minus 1. */
int ecdsa_public_key(pke_curve_t curve, const uint8_t *priv, uint8_t *pub);

/* SIGN_OK when the point is on the curve and not infinity */
int ecdsa_check_public_key(pke_curve_t curve, const uint8_t *pub);

/*
 * Sign a hash of 1 to 64 bytes, sig is r then s.
 * nonce_hash should be the hash that made hash.
 */
int ecdsa_sign_hash(pke_curve_t curve, const uint8_t *priv, sign_hash_t nonce_hash,
                    const uint8_t *hash, uint32_t hash_len, uint8_t *sig);

/*
 * Returns SIGN_OK, SIGN_BAD for a bad signature, or SIGN_ERR_KEY if pub is
 * not on the curve.
 */
int ecdsa_verify_hash(pke_curve_t curve, const uint8_t *pub,
                      const uint8_t *hash, uint32_t hash_len, const uint8_t *sig);

/* The same with the message hashed here by hash (SHA-256 or SHA-512). */
int ecdsa_sign(pke_curve_t curve, const uint8_t *priv, sign_hash_t hash,
               const uint8_t *msg, uint32_t msg_len, uint8_t *sig);
int ecdsa_verify(pke_curve_t curve, const uint8_t *pub, sign_hash_t hash,
                 const uint8_t *msg, uint32_t msg_len, const uint8_t *sig);

/* Ed25519, RFC 8032 section 5.1, pure (no context, no prehash). */

int ed25519_public_key(const uint8_t seed[32], uint8_t pub[32]);

/* Sign a message. The public key comes from the seed. */
int ed25519_sign(const uint8_t seed[32], const uint8_t *msg, uint32_t msg_len,
                 uint8_t sig[64]);

/*
 * Returns SIGN_OK, SIGN_BAD for a bad signature, or SIGN_ERR_KEY if pub does
 * not decode.
 */
int ed25519_verify(const uint8_t pub[32], const uint8_t *msg, uint32_t msg_len,
                   const uint8_t sig[64]);

#ifdef __cplusplus
}
#endif

#endif
