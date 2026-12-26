/*
 * bio_cores.h: BIO core programs built from main.c by bioc.py
 */

#ifndef BIO_CORES_H
#define BIO_CORES_H

#include <stdint.h>

#define BIO_HAS_SHARED 1

struct bio_shared_vars {
    volatile uint32_t servo_us;
};

static union {
    struct bio_shared_vars vars;
    uint8_t page[4096];
} bio_shared_block __attribute__((aligned(4096)));

_Static_assert(sizeof(bio_shared_block) == 4096,
               "shared variables must fit one page");

#define servo_us (bio_shared_block.vars.servo_us)

static const uint32_t bio_servo_c0_pins = 0x00000000u;
static const uint32_t bio_servo_c0_arg_pins = 0x1u;

static const uint32_t bio_servo_c0[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x07C000EF,  /* 004: jal x1,80 */
    0x0000006F,  /* 008: jal x0,8 */
    0x000F8713,  /* 00C: addi x14,x31,0 */
    0x000007B7,  /* 010: lui x15,0x0 */
    0x09C7A583,  /* 014: lw x11,156(x15) */
    0x00D5A6B7,  /* 018: lui x13,0xd5a */
    0x00100793,  /* 01C: addi x15,x0,1 */
    0x00A79533,  /* 020: sll x10,x15,x10 */
    0x2BC00313,  /* 024: addi x6,x0,700 */
    0xF8068693,  /* 028: addi x13,x13,-128 */
    0x0005A783,  /* 02C: lw x15,0(x11) */
    0x000F8613,  /* 030: addi x12,x31,0 */
    0x00050D13,  /* 034: addi x26,x10,0 */
    0x00050A93,  /* 038: addi x21,x10,0 */
    0x00050C13,  /* 03C: addi x24,x10,0 */
    0x026787B3,  /* 040: mul x15,x15,x6 */
    0x00C787B3,  /* 044: add x15,x15,x12 */
    0x000F8613,  /* 048: addi x12,x31,0 */
    0x40F60633,  /* 04C: sub x12,x12,x15 */
    0x00261293,  /* 050: slli x5,x12,0x2 */
    0xFE02CAE3,  /* 054: blt x5,x0,48 */
    0x00050D13,  /* 058: addi x26,x10,0 */
    0x00000793,  /* 05C: addi x15,x0,0 */
    0x00078A93,  /* 060: addi x21,x15,0 */
    0x00050C13,  /* 064: addi x24,x10,0 */
    0x00D70733,  /* 068: add x14,x14,x13 */
    0x000F8793,  /* 06C: addi x15,x31,0 */
    0x40E787B3,  /* 070: sub x15,x15,x14 */
    0x00279613,  /* 074: slli x12,x15,0x2 */
    0xFE064AE3,  /* 078: blt x12,x0,6c */
    0xFB1FF06F,  /* 07C: jal x0,2c */
    0xFFC10113,  /* 080: addi x2,x2,-4 */
    0x00112023,  /* 084: sw x1,0(x2) */
    0x00080713,  /* 088: addi x14,x16,0 */
    0x000007B7,  /* 08C: lui x15,0x0 */
    0x08E7AE23,  /* 090: sw x14,156(x15) */
    0x00080513,  /* 094: addi x10,x16,0 */
    0xF75FF0EF,  /* 098: jal x1,c */
    0x00000000,  /* 09C: data */
};

static const uint32_t bio_measure_c1_pins = 0x00000000u;
static const uint32_t bio_measure_c1_arg_pins = 0x1u;

static const uint32_t bio_measure_c1[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x068000EF,  /* 004: jal x1,6c */
    0x0000006F,  /* 008: jal x0,8 */
    0x00100793,  /* 00C: addi x15,x0,1 */
    0x04000713,  /* 010: addi x14,x0,64 */
    0x00871713,  /* 014: slli x14,x14,0x8 */
    0x00871713,  /* 018: slli x14,x14,0x8 */
    0x00871713,  /* 01C: slli x14,x14,0x8 */
    0x00A79533,  /* 020: sll x10,x15,x10 */
    0xFFF70713,  /* 024: addi x14,x14,-1 */
    0x002006B7,  /* 028: lui x13,0x200 */
    0x000A8793,  /* 02C: addi x15,x21,0 */
    0x00A7F7B3,  /* 030: and x15,x15,x10 */
    0xFE079CE3,  /* 034: bne x15,x0,2c */
    0x000A8793,  /* 038: addi x15,x21,0 */
    0x00A7F7B3,  /* 03C: and x15,x15,x10 */
    0xFE078CE3,  /* 040: beq x15,x0,38 */
    0x000F8613,  /* 044: addi x12,x31,0 */
    0x000A8793,  /* 048: addi x15,x21,0 */
    0x00A7F7B3,  /* 04C: and x15,x15,x10 */
    0xFE079CE3,  /* 050: bne x15,x0,48 */
    0x000F8793,  /* 054: addi x15,x31,0 */
    0x40C787B3,  /* 058: sub x15,x15,x12 */
    0x00E7F7B3,  /* 05C: and x15,x15,x14 */
    0x00078993,  /* 060: addi x19,x15,0 */
    0x00068E13,  /* 064: addi x28,x13,0 */
    0xFC5FF06F,  /* 068: jal x0,2c */
    0xFFC10113,  /* 06C: addi x2,x2,-4 */
    0x00112023,  /* 070: sw x1,0(x2) */
    0x00088793,  /* 074: addi x15,x17,0 */
    0x00088513,  /* 078: addi x10,x17,0 */
    0xF91FF0EF,  /* 07C: jal x1,c */
};

#endif
