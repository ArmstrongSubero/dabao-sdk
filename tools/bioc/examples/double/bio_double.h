/*
 * bio_double.h: BIO core program built from double.c by bioc.py
 *
 * 7 words, 28 of 4096 bytes.
 */

#ifndef BIO_DOUBLE_H
#define BIO_DOUBLE_H

#include <stdint.h>

#define BIO_DOUBLE_WORDS 7u

static const uint32_t bio_double[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x008000EF,  /* 004: jal x1,c */
    0x0000006F,  /* 008: jal x0,8 */
    0x00080793,  /* 00C: addi x15,x16,0 */
    0x00179793,  /* 010: slli x15,x15,0x1 */
    0x00078893,  /* 014: addi x17,x15,0 */
    0xFF5FF06F,  /* 018: jal x0,c */
};

#endif
