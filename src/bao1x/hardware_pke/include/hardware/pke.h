/*
 * pke.h
 * Public key engine driver for the Baochip-1x
 *
 * Copyright (c) 2026 Armstrong Subero
 * Ported from the CrossBar Daric SDK and changed for the Baochip
 * Copyright (c) 2024 to 2026 CrossBar, Inc.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _HARDWARE_PKE_H
#define _HARDWARE_PKE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Big numbers are 32 bit words, lowest word first
// Points hold x then y in the same word order
// PKE calls clear the SCE RAM, so set the AES key again after

// Status codes
#define PKE_OK               0
#define PKE_ERR_ARG        (-1)   // Bad argument
#define PKE_ERR_TIMEOUT    (-2)   // Engine did not finish
#define PKE_ERR_NOT_COPRIME (-3)  // Inverse does not exist

// Modular arithmetic, n is odd and 65 to 8191 bits
// x and y are below 2^bits(n) and out is n_words long
// Lengths are in words, 256 at most
int pke_mod_add(const uint32_t *x, uint32_t x_words,
                const uint32_t *y, uint32_t y_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);
int pke_mod_sub(const uint32_t *x, uint32_t x_words,
                const uint32_t *y, uint32_t y_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);
int pke_mod_mul(const uint32_t *x, uint32_t x_words,
                const uint32_t *y, uint32_t y_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);
int pke_mod_exp(const uint32_t *x, uint32_t x_words,
                const uint32_t *e, uint32_t e_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);

// out = 1 / x mod n, n is odd or even and 65 to 4096 bits
// x is 128 words at most
int pke_mod_inv(const uint32_t *x, uint32_t x_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);

// out = gcd(x, y), both above zero and 128 words at most
// out holds the longer length rounded up to an even count
int pke_gcd(const uint32_t *x, uint32_t x_words,
            const uint32_t *y, uint32_t y_words, uint32_t *out);

// Curve codes used by the engine
typedef enum {
    PKE_SECP192K1 = 0x00,
    PKE_SECP192R1 = 0x80,
    PKE_SECP224K1 = 0x01,
    PKE_SECP224R1 = 0x81,
    PKE_SECP256K1 = 0x02,
    PKE_SECP256R1 = 0x82,
    PKE_SECP384R1 = 0x83,
    PKE_SECP521R1 = 0x84,
} pke_curve_t;

// Words in one coordinate, same as the scalar k
uint32_t pke_ecc_words(pke_curve_t curve);

// Base point G, NULL for an unknown curve
const uint32_t *pke_ecc_base_point(pke_curve_t curve);

// k is pke_ecc_words(curve) words and must not be zero
// Points hold twice that many words

// out = k * p
int pke_ecc_point_mul(pke_curve_t curve, const uint32_t *k,
                      const uint32_t *p, uint32_t *out);

// out = k * G
int pke_ecc_point_mul_base(pke_curve_t curve, const uint32_t *k, uint32_t *out);

// out = a + b, a and b can be the same point
int pke_ecc_point_add(pke_curve_t curve, const uint32_t *a,
                      const uint32_t *b, uint32_t *out);

// out = 2 * p
int pke_ecc_point_double(pke_curve_t curve, const uint32_t *p, uint32_t *out);

// X25519 from RFC 7748, 32 bytes little endian

// Uses k as given, without clamping
int pke_x25519(const uint8_t k[32], const uint8_t u[32], uint8_t out[32]);

// Clamp the private key first
int pke_x25519_public(const uint8_t priv[32], uint8_t pub[32]);
int pke_x25519_shared(const uint8_t priv[32], const uint8_t peer_pub[32],
                      uint8_t shared[32]);

// Ed25519 affine point, 32 bytes little endian
typedef struct {
    uint8_t x[32];
    uint8_t y[32];
} pke_ed_point_t;

// Ed25519 point operations, signing is in sign.h
int pke_ed25519_point_mul(const uint8_t k[32], const pke_ed_point_t *p,
                          pke_ed_point_t *out);
int pke_ed25519_point_mul_base(const uint8_t k[32], pke_ed_point_t *out);
int pke_ed25519_point_add(const pke_ed_point_t *a, const pke_ed_point_t *b,
                          pke_ed_point_t *out);
int pke_ed25519_point_double(const pke_ed_point_t *p, pke_ed_point_t *out);

// Runs while the PKE is busy, keep off the SCE and PKE inside it
void pke_busy_hook(uint32_t fn);

// PLL settings and measured clocks
typedef struct {
    uint32_t pllmn;
    uint32_t pllq;
    uint32_t cgusec;
    uint32_t cgusel0;
    uint32_t fdpke;
    uint32_t fsvld;
    uint32_t fclk_mhz;
    uint32_t pke_mhz;
    uint32_t pll0_mhz;
    uint32_t pll1_mhz;
} pke_clock_status_t;

// Set PLL1 to about 174 MHz, the first PKE call does this too
void pke_clock_init(void);

// PKE clock is PLL1 * (fd + 1) / 256
void pke_set_clock_divider(uint32_t fd);

// Read the clocks back
void pke_clock_status(pke_clock_status_t *s);

// Shared with the other PKE files
int  pke_sce_prepare(uint32_t extra_clocks);
int  pke_wait_fr(volatile uint32_t *fr, uint32_t ms);
int  pke_run(uint32_t fn, uint32_t ms);
void pke_seg_write(volatile uint32_t *seg, const uint32_t *src, uint32_t words);
void pke_seg_zero(volatile uint32_t *seg, uint32_t words);
void pke_seg_read(uint32_t *dst, const volatile uint32_t *seg, uint32_t words);
uint32_t pke_bn_words(const uint32_t *x, uint32_t words);
uint32_t pke_bn_bits(const uint32_t *x, uint32_t words);

#ifdef __cplusplus
}
#endif

#endif
