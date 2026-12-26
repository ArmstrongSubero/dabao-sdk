/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * AES driver for the Baochip-1x SCE
 * AES-128, 192 and 256 in ECB, CBC, CTR, OFB and CFB
 */

#ifndef _HARDWARE_AES_H
#define _HARDWARE_AES_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Key sizes */
#define AES_KEY_128     16
#define AES_KEY_192     24
#define AES_KEY_256     32

/* Block cipher modes, the opt_mode field of the AES OPT register */
#define AES_MODE_ECB    0
#define AES_MODE_CBC    1
#define AES_MODE_CTR    2
#define AES_MODE_OFB    3
#define AES_MODE_CFB    4

/*
 * Set the key, key_len is AES_KEY_128, AES_KEY_192 or AES_KEY_256.
 * Returns 0, or -1 on a bad length.
 */
int aes_set_key(const uint8_t *key, uint32_t key_len);

/*
 * Encrypt in ECB mode, len is a multiple of 16.
 * Returns 0, or -1 on a bad length.
 */
int aes_encrypt(const uint8_t *in, uint8_t *out, uint32_t len);

/*
 * Decrypt in ECB mode, len is a multiple of 16.
 * Returns 0, or -1 on a bad length.
 */
int aes_decrypt(const uint8_t *in, uint8_t *out, uint32_t len);

/*
 * Set the IV or the CTR counter block, call it after aes_set_key.
 * The next calls continue the same message. The CTR count is 32 bits
 * and wraps without a carry. Returns 0.
 */
int aes_set_iv(const uint8_t *iv);

/*
 * Encrypt or decrypt in the given mode, len is a multiple of 16.
 * Returns 0, or -1 on a bad length or mode.
 */
int aes_encrypt_mode(uint32_t mode, const uint8_t *in, uint8_t *out, uint32_t len);
int aes_decrypt_mode(uint32_t mode, const uint8_t *in, uint8_t *out, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif
