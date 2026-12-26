/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Big number ALU driver for the Baochip-1x SCE
 * Ported from the CrossBar Daric SDK drivers/Src/sce/alu.c and
 * middleware/crossbar/crypto/ll_api.c
 * (Copyright 2024 to 2026 CrossBar, Inc., Apache 2.0).
 *
 * Divide, add and subtract take the least significant word first.
 * Shift, logic and byte exchange take the most significant word first.
 * An AES key survives an ALU call.
 */

#ifndef _HARDWARE_ALU_H
#define _HARDWARE_ALU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ALU_OK           0
#define ALU_ERR_ARG    (-1)
#define ALU_ERR_TIMEOUT (-2)
#define ALU_ERR_NOT_COPRIME (-3)

/* Largest modulus for the alu_mod_ functions, in 32 bit words */
#define ALU_MOD_MAX_WORDS 64u

/* Truth table bits for alu_logic: output 1 where the input pair is set */
#define ALU_LOGIC_11    (1u << 7)
#define ALU_LOGIC_01    (1u << 6)
#define ALU_LOGIC_10    (1u << 5)
#define ALU_LOGIC_00    (1u << 4)
#define ALU_AND         (ALU_LOGIC_11)
#define ALU_OR          (ALU_LOGIC_11 | ALU_LOGIC_01 | ALU_LOGIC_10)
#define ALU_XOR         (ALU_LOGIC_01 | ALU_LOGIC_10)

/*
 * q = x / y, r = x mod y. Up to 256 words, x below 2^8191, y not zero.
 * Round q and r up to an even word count. One of q and r may be NULL.
 */
int alu_div(const uint32_t *x, uint32_t x_words,
            const uint32_t *y, uint32_t y_words,
            uint32_t *q, uint32_t *q_words,
            uint32_t *r, uint32_t *r_words);

/*
 * sum = x + y, diff = x minus y. Even word counts up to 256, values
 * below 2^8191. The result is max(x_words, y_words) words.
 * alu_sub needs x_words >= y_words. carry and borrow may be NULL.
 */
int alu_add(const uint32_t *x, uint32_t x_words,
            const uint32_t *y, uint32_t y_words,
            uint32_t *sum, uint32_t *carry);
int alu_sub(const uint32_t *x, uint32_t x_words,
            const uint32_t *y, uint32_t y_words,
            uint32_t *diff, uint32_t *borrow);

/*
 * Most significant word first. out is words rounded up to even.
 * bits and count are 0 to 255.
 */
int alu_shift_right(const uint32_t *in, uint32_t words, uint32_t bits,
                    uint32_t *out);
int alu_shift_right_words(const uint32_t *in, uint32_t words, uint32_t count,
                          uint32_t *out);

/*
 * Bitwise logic, most significant word first, op from the ALU_LOGIC_ bits.
 * out holds max(x_words, y_words) rounded up to even.
 */
int alu_logic(const uint32_t *x, uint32_t x_words,
              const uint32_t *y, uint32_t y_words,
              uint32_t op, uint32_t *out);

/* Byte exchange of up to 252 words, out is words rounded up to even */
int alu_byte_exchange(const uint32_t *in, uint32_t words, uint32_t *out);

/*
 * Modular math, least significant word first. n is not zero.
 * Operands are up to ALU_MOD_MAX_WORDS words, out holds n_words words.
 */
int alu_mod_add(const uint32_t *x, uint32_t x_words,
                const uint32_t *y, uint32_t y_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);
int alu_mod_sub(const uint32_t *x, uint32_t x_words,
                const uint32_t *y, uint32_t y_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);
int alu_mod_mul(const uint32_t *x, uint32_t x_words,
                const uint32_t *y, uint32_t y_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);

/* out = x ^ e mod n */
int alu_mod_exp(const uint32_t *x, uint32_t x_words,
                const uint32_t *e, uint32_t e_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);

/* out = 1 / x mod n. Returns ALU_ERR_NOT_COPRIME if no inverse exists. */
int alu_mod_inv(const uint32_t *x, uint32_t x_words,
                const uint32_t *n, uint32_t n_words, uint32_t *out);

/* out = gcd(x, y), written as max(x_words, y_words) words. */
int alu_gcd(const uint32_t *x, uint32_t x_words,
            const uint32_t *y, uint32_t y_words, uint32_t *out);

#ifdef __cplusplus
}
#endif

#endif
