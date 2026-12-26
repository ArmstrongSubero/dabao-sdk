/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * SHA driver for the Baochip-1x SCE
 * sha256_hash takes up to 55 bytes. The streaming calls take any length
 * with SHA-256, SHA-512 or HMAC, and need no sha256_init.
 */

#ifndef _HARDWARE_SHA_H
#define _HARDWARE_SHA_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SHA256_DIGEST_SIZE  32
#define SHA256_BLOCK_SIZE   64
#define SHA512_DIGEST_SIZE  64
#define SHA512_BLOCK_SIZE   128

/* Return codes of the streaming and HMAC calls */
#define SHA_OK              0
#define SHA_ERR_ARG         (-1)    /* NULL pointer with a nonzero length */
#define SHA_ERR_STATE       (-2)    /* context not initialised, or already final */
#define SHA_ERR_TIMEOUT     (-3)    /* the engine did not finish */

/* Internal state, do not touch */
typedef struct {
    uint32_t state[16];
    uint8_t  buf[SHA512_BLOCK_SIZE];
    uint64_t total;
    uint32_t buf_len;
    uint32_t flags;
} sha2_stream_t;

typedef struct { sha2_stream_t s; } sha256_ctx_t;
typedef struct { sha2_stream_t s; } sha512_ctx_t;
/* key holds the HMAC key block (the key, or its hash, padded with zeros) */
typedef struct { sha2_stream_t s; uint32_t key[SHA256_BLOCK_SIZE / 4]; } hmac_sha256_ctx_t;
typedef struct { sha2_stream_t s; uint32_t key[SHA512_BLOCK_SIZE / 4]; } hmac_sha512_ctx_t;

/* Load the SHA-256 constants, call it before sha256_hash */
void sha256_init(void);

/*
 * SHA-256 of up to 55 bytes, digest is 32 bytes.
 * Returns 0, or -1 if msg_len is over 55.
 */
int sha256_hash(const uint8_t *msg, uint32_t msg_len, uint8_t *digest);

/*
 * Streaming hashes, init, update as often as needed, then final.
 * Returns SHA_OK or a SHA_ERR code. Start again from init after an error.
 */
int sha256_stream_init(sha256_ctx_t *ctx);
int sha256_stream_update(sha256_ctx_t *ctx, const uint8_t *data, uint32_t len);
int sha256_stream_final(sha256_ctx_t *ctx, uint8_t *digest);

int sha512_stream_init(sha512_ctx_t *ctx);
int sha512_stream_update(sha512_ctx_t *ctx, const uint8_t *data, uint32_t len);
int sha512_stream_final(sha512_ctx_t *ctx, uint8_t *digest);

/* SHA-512 of a whole message in one call; digest is 64 bytes. */
int sha512_hash(const uint8_t *msg, uint32_t msg_len, uint8_t *digest);

/*
 * HMAC with keys of any length, mac is 32 or 64 bytes.
 * final clears the context and the key.
 */
int hmac_sha256(const uint8_t *key, uint32_t key_len, const uint8_t *msg, uint32_t msg_len,
                uint8_t *mac);
int hmac_sha256_init(hmac_sha256_ctx_t *ctx, const uint8_t *key, uint32_t key_len);
int hmac_sha256_update(hmac_sha256_ctx_t *ctx, const uint8_t *data, uint32_t len);
int hmac_sha256_final(hmac_sha256_ctx_t *ctx, uint8_t *mac);

int hmac_sha512(const uint8_t *key, uint32_t key_len, const uint8_t *msg, uint32_t msg_len,
                uint8_t *mac);
int hmac_sha512_init(hmac_sha512_ctx_t *ctx, const uint8_t *key, uint32_t key_len);
int hmac_sha512_update(hmac_sha512_ctx_t *ctx, const uint8_t *data, uint32_t len);
int hmac_sha512_final(hmac_sha512_ctx_t *ctx, uint8_t *mac);

#ifdef __cplusplus
}
#endif

#endif
