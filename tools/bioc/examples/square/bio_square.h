/*
 * bio_square.h: BIO core program built from square.c by bioc.py
 *
 * 12 words, 48 of 4096 bytes.
 */

#ifndef BIO_SQUARE_H
#define BIO_SQUARE_H

#include <stdint.h>

#define BIO_SQUARE_WORDS 12u

static const uint32_t bio_square[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x008000EF,  /* 004: jal x1,c */
    0x0000006F,  /* 008: jal x0,8 */
    0x00080793,  /* 00C: addi x15,x16,0 */
    0x00078D13,  /* 010: addi x26,x15,0 */
    0x00078C13,  /* 014: addi x24,x15,0 */
    0xFFF7C713,  /* 018: xori x14,x15,-1 */
    0x00078B13,  /* 01C: addi x22,x15,0 */
    0x00000A13,  /* 020: addi x20,x0,0 */
    0x00070B93,  /* 024: addi x23,x14,0 */
    0x00000A13,  /* 028: addi x20,x0,0 */
    0xFF1FF06F,  /* 02C: jal x0,1c */
};

#endif
