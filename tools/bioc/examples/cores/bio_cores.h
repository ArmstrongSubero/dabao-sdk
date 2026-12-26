/*
 * bio_cores.h: BIO core programs built from main.c by bioc.py
 */

#ifndef BIO_CORES_H
#define BIO_CORES_H

#include <stdint.h>

static const uint32_t bio_fast_c0_pins = 0x00000004u;
static const uint32_t bio_fast_c0_arg_pins = 0x0u;

static const uint32_t bio_fast_c0[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x064000EF,  /* 004: jal x1,68 */
    0x0000006F,  /* 008: jal x0,8 */
    0x000F8713,  /* 00C: addi x14,x31,0 */
    0x000AB7B7,  /* 010: lui x15,0xab */
    0xE6078793,  /* 014: addi x15,x15,-416 */
    0x00F70733,  /* 018: add x14,x14,x15 */
    0x000F8793,  /* 01C: addi x15,x31,0 */
    0x40E787B3,  /* 020: sub x15,x15,x14 */
    0x00279693,  /* 024: slli x13,x15,0x2 */
    0xFE06CAE3,  /* 028: blt x13,x0,1c */
    0x00008067,  /* 02C: jalr x0,0(x1) */
    0xFF810113,  /* 030: addi x2,x2,-8 */
    0x00112223,  /* 034: sw x1,4(x2) */
    0x00812023,  /* 038: sw x8,0(x2) */
    0x00400413,  /* 03C: addi x8,x0,4 */
    0x00040D13,  /* 040: addi x26,x8,0 */
    0x00040A93,  /* 044: addi x21,x8,0 */
    0x00040C13,  /* 048: addi x24,x8,0 */
    0xFC1FF0EF,  /* 04C: jal x1,c */
    0x00040D13,  /* 050: addi x26,x8,0 */
    0x00000793,  /* 054: addi x15,x0,0 */
    0x00078A93,  /* 058: addi x21,x15,0 */
    0x00040C13,  /* 05C: addi x24,x8,0 */
    0xFADFF0EF,  /* 060: jal x1,c */
    0xFD9FF06F,  /* 064: jal x0,3c */
    0xFFC10113,  /* 068: addi x2,x2,-4 */
    0x00112023,  /* 06C: sw x1,0(x2) */
    0xFC1FF0EF,  /* 070: jal x1,30 */
};

static const uint32_t bio_slow_c1_pins = 0x00000008u;
static const uint32_t bio_slow_c1_arg_pins = 0x0u;

static const uint32_t bio_slow_c1[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x080000EF,  /* 004: jal x1,84 */
    0x0000006F,  /* 008: jal x0,8 */
    0x000F8713,  /* 00C: addi x14,x31,0 */
    0x000AB7B7,  /* 010: lui x15,0xab */
    0xE6078793,  /* 014: addi x15,x15,-416 */
    0x00F707B3,  /* 018: add x15,x14,x15 */
    0x000F8693,  /* 01C: addi x13,x31,0 */
    0x40F686B3,  /* 020: sub x13,x13,x15 */
    0x00269613,  /* 024: slli x12,x13,0x2 */
    0xFE064AE3,  /* 028: blt x12,x0,1c */
    0x001567B7,  /* 02C: lui x15,0x156 */
    0xCC078793,  /* 030: addi x15,x15,-832 */
    0x00F70733,  /* 034: add x14,x14,x15 */
    0x000F8793,  /* 038: addi x15,x31,0 */
    0x40E787B3,  /* 03C: sub x15,x15,x14 */
    0x00279693,  /* 040: slli x13,x15,0x2 */
    0xFE06CAE3,  /* 044: blt x13,x0,38 */
    0x00008067,  /* 048: jalr x0,0(x1) */
    0xFF810113,  /* 04C: addi x2,x2,-8 */
    0x00112223,  /* 050: sw x1,4(x2) */
    0x00812023,  /* 054: sw x8,0(x2) */
    0x00800413,  /* 058: addi x8,x0,8 */
    0x00040D13,  /* 05C: addi x26,x8,0 */
    0x00040A93,  /* 060: addi x21,x8,0 */
    0x00040C13,  /* 064: addi x24,x8,0 */
    0xFA5FF0EF,  /* 068: jal x1,c */
    0x00040D13,  /* 06C: addi x26,x8,0 */
    0x00000793,  /* 070: addi x15,x0,0 */
    0x00078A93,  /* 074: addi x21,x15,0 */
    0x00040C13,  /* 078: addi x24,x8,0 */
    0xF91FF0EF,  /* 07C: jal x1,c */
    0xFD9FF06F,  /* 080: jal x0,58 */
    0xFFC10113,  /* 084: addi x2,x2,-4 */
    0x00112023,  /* 088: sw x1,0(x2) */
    0xFC1FF0EF,  /* 08C: jal x1,4c */
};

static const uint32_t bio_watch_c2_pins = 0x00000000u;
static const uint32_t bio_watch_c2_arg_pins = 0x0u;

static const uint32_t bio_watch_c2[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x088000EF,  /* 004: jal x1,8c */
    0x0000006F,  /* 008: jal x0,8 */
    0x000F8693,  /* 00C: addi x13,x31,0 */
    0x04000613,  /* 010: addi x12,x0,64 */
    0x00861613,  /* 014: slli x12,x12,0x8 */
    0x00861613,  /* 018: slli x12,x12,0x8 */
    0x00861613,  /* 01C: slli x12,x12,0x8 */
    0xFFF60613,  /* 020: addi x12,x12,-1 */
    0x00CAF7B7,  /* 024: lui x15,0xcaf */
    0x12078793,  /* 028: addi x15,x15,288 */
    0x00C6F6B3,  /* 02C: and x13,x13,x12 */
    0x00F686B3,  /* 030: add x13,x13,x15 */
    0x00000593,  /* 034: addi x11,x0,0 */
    0x00000513,  /* 038: addi x10,x0,0 */
    0x00000793,  /* 03C: addi x15,x0,0 */
    0x000F8713,  /* 040: addi x14,x31,0 */
    0x00C77733,  /* 044: and x14,x14,x12 */
    0x40D70733,  /* 048: sub x14,x14,x13 */
    0x00271313,  /* 04C: slli x6,x14,0x2 */
    0x00034863,  /* 050: blt x6,x0,60 */
    0x00050993,  /* 054: addi x19,x10,0 */
    0x00058993,  /* 058: addi x19,x11,0 */
    0x00008067,  /* 05C: jalr x0,0(x1) */
    0x000A8313,  /* 060: addi x6,x21,0 */
    0xFFF7C793,  /* 064: xori x15,x15,-1 */
    0x0067F7B3,  /* 068: and x15,x15,x6 */
    0x0047F713,  /* 06C: andi x14,x15,4 */
    0x0087F793,  /* 070: andi x15,x15,8 */
    0x00F037B3,  /* 074: sltu x15,x0,x15 */
    0x00E03733,  /* 078: sltu x14,x0,x14 */
    0x00F585B3,  /* 07C: add x11,x11,x15 */
    0x00E50533,  /* 080: add x10,x10,x14 */
    0x00030793,  /* 084: addi x15,x6,0 */
    0xFB9FF06F,  /* 088: jal x0,40 */
    0xFFC10113,  /* 08C: addi x2,x2,-4 */
    0x00112023,  /* 090: sw x1,0(x2) */
    0xF79FF0EF,  /* 094: jal x1,c */
    0x0000006F,  /* 098: jal x0,98 */
};

#endif
