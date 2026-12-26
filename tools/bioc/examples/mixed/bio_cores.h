/*
 * bio_cores.h: BIO core programs built from main.c by bioc.py
 */

#ifndef BIO_CORES_H
#define BIO_CORES_H

#include <stdint.h>

static const uint32_t bio_strobe_c0_pins = 0x00000000u;
static const uint32_t bio_strobe_c0_arg_pins = 0x0u;

static const uint32_t bio_strobe_c0[] = {
    0x00080293,  /* 000: addi x5,x16,0 */
    0x00028D13,  /* 004: addi x26,x5,0 */
    0x00028C13,  /* 008: addi x24,x5,0 */
    0xFFF2C313,  /* 00C: xori x6,x5,-1 */
    0x00028B13,  /* 010: addi x22,x5,0 */
    0x00000A13,  /* 014: addi x20,x0,0 */
    0x00030B93,  /* 018: addi x23,x6,0 */
    0x00000A13,  /* 01C: addi x20,x0,0 */
    0xFF1FF06F,  /* 020: jal x0,10 */
};

static const uint32_t bio_count_edges_c1_pins = 0x00000000u;
static const uint32_t bio_count_edges_c1_arg_pins = 0x1u;

static const uint32_t bio_count_edges_c1[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x07C000EF,  /* 004: jal x1,80 */
    0x0000006F,  /* 008: jal x0,8 */
    0x04000613,  /* 00C: addi x12,x0,64 */
    0x00861613,  /* 010: slli x12,x12,0x8 */
    0x00861613,  /* 014: slli x12,x12,0x8 */
    0x00861613,  /* 018: slli x12,x12,0x8 */
    0x00100313,  /* 01C: addi x6,x0,1 */
    0xFFF60613,  /* 020: addi x12,x12,-1 */
    0x00A31333,  /* 024: sll x6,x6,x10 */
    0x002002B7,  /* 028: lui x5,0x200 */
    0x000F8393,  /* 02C: addi x7,x31,0 */
    0x000A8793,  /* 030: addi x15,x21,0 */
    0x00A7D7B3,  /* 034: srl x15,x15,x10 */
    0x0017F793,  /* 038: andi x15,x15,1 */
    0x00000693,  /* 03C: addi x13,x0,0 */
    0x000F8713,  /* 040: addi x14,x31,0 */
    0x40770733,  /* 044: sub x14,x14,x7 */
    0x00C77733,  /* 048: and x14,x14,x12 */
    0x00B76863,  /* 04C: bltu x14,x11,5c */
    0x00068993,  /* 050: addi x19,x13,0 */
    0x00028E13,  /* 054: addi x28,x5,0 */
    0xFD5FF06F,  /* 058: jal x0,2c */
    0x000A8713,  /* 05C: addi x14,x21,0 */
    0x00E37733,  /* 060: and x14,x6,x14 */
    0x00070A63,  /* 064: beq x14,x0,78 */
    0xFC079CE3,  /* 068: bne x15,x0,40 */
    0x00168693,  /* 06C: addi x13,x13,1 */
    0x00100793,  /* 070: addi x15,x0,1 */
    0xFCDFF06F,  /* 074: jal x0,40 */
    0x00000793,  /* 078: addi x15,x0,0 */
    0xFC5FF06F,  /* 07C: jal x0,40 */
    0xFFC10113,  /* 080: addi x2,x2,-4 */
    0x00112023,  /* 084: sw x1,0(x2) */
    0x00088513,  /* 088: addi x10,x17,0 */
    0x00088593,  /* 08C: addi x11,x17,0 */
    0xF7DFF0EF,  /* 090: jal x1,c */
};

#endif
