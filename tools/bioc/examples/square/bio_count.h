/*
 * bio_count.h: BIO core program built from count.c by bioc.py
 *
 * 32 words, 128 of 4096 bytes.
 */

#ifndef BIO_COUNT_H
#define BIO_COUNT_H

#include <stdint.h>

#define BIO_COUNT_WORDS 32u

static const uint32_t bio_count[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x008000EF,  /* 004: jal x1,c */
    0x0000006F,  /* 008: jal x0,8 */
    0x00098593,  /* 00C: addi x11,x19,0 */
    0x04000693,  /* 010: addi x13,x0,64 */
    0x00869693,  /* 014: slli x13,x13,0x8 */
    0x00869693,  /* 018: slli x13,x13,0x8 */
    0x00869693,  /* 01C: slli x13,x13,0x8 */
    0xFFF68693,  /* 020: addi x13,x13,-1 */
    0x00098793,  /* 024: addi x15,x19,0 */
    0x000F8713,  /* 028: addi x14,x31,0 */
    0x00D77733,  /* 02C: and x14,x14,x13 */
    0x00F70733,  /* 030: add x14,x14,x15 */
    0x000A8793,  /* 034: addi x15,x21,0 */
    0x00000513,  /* 038: addi x10,x0,0 */
    0x00F5F7B3,  /* 03C: and x15,x11,x15 */
    0x00078613,  /* 040: addi x12,x15,0 */
    0x000F8793,  /* 044: addi x15,x31,0 */
    0x00D7F7B3,  /* 048: and x15,x15,x13 */
    0x40E787B3,  /* 04C: sub x15,x15,x14 */
    0x00279313,  /* 050: slli x6,x15,0x2 */
    0x00034663,  /* 054: blt x6,x0,60 */
    0x00050893,  /* 058: addi x17,x10,0 */
    0xFC9FF06F,  /* 05C: jal x0,24 */
    0x000A8793,  /* 060: addi x15,x21,0 */
    0x00F5F7B3,  /* 064: and x15,x11,x15 */
    0x00078863,  /* 068: beq x15,x0,78 */
    0x00163613,  /* 06C: sltiu x12,x12,1 */
    0x00C50533,  /* 070: add x10,x10,x12 */
    0xFCDFF06F,  /* 074: jal x0,40 */
    0x00000613,  /* 078: addi x12,x0,0 */
    0xFC9FF06F,  /* 07C: jal x0,44 */
};

#endif
