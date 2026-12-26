/*
 * bio_cores.h: BIO core programs built from main.c by bioc.py
 */

#ifndef BIO_CORES_H
#define BIO_CORES_H

#include <stdint.h>

static const uint32_t bio_blink_c0_pins = 0x00000004u;
static const uint32_t bio_blink_c0_arg_pins = 0x0u;

static const uint32_t bio_blink_c0[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x078000EF,  /* 004: jal x1,7c */
    0x00000013,  /* 008: addi x0,x0,0 */
    0x0000006F,  /* 00C: jal x0,c */
    0x000F8713,  /* 010: addi x14,x31,0 */
    0x042C27B7,  /* 014: lui x15,0x42c2 */
    0xD8078793,  /* 018: addi x15,x15,-640 */
    0x000AB6B7,  /* 01C: lui x13,0xab */
    0x00F707B3,  /* 020: add x15,x14,x15 */
    0xE6068693,  /* 024: addi x13,x13,-416 */
    0x00D70733,  /* 028: add x14,x14,x13 */
    0x000F8613,  /* 02C: addi x12,x31,0 */
    0x40E60633,  /* 030: sub x12,x12,x14 */
    0x00261593,  /* 034: slli x11,x12,0x2 */
    0xFE05CAE3,  /* 038: blt x11,x0,2c */
    0xFEF716E3,  /* 03C: bne x14,x15,28 */
    0x00008067,  /* 040: jalr x0,0(x1) */
    0xFF810113,  /* 044: addi x2,x2,-8 */
    0x00112223,  /* 048: sw x1,4(x2) */
    0x00812023,  /* 04C: sw x8,0(x2) */
    0x00400413,  /* 050: addi x8,x0,4 */
    0x00040D13,  /* 054: addi x26,x8,0 */
    0x00040A93,  /* 058: addi x21,x8,0 */
    0x00040C13,  /* 05C: addi x24,x8,0 */
    0xFB1FF0EF,  /* 060: jal x1,10 */
    0x00040D13,  /* 064: addi x26,x8,0 */
    0x00000793,  /* 068: addi x15,x0,0 */
    0x00078A93,  /* 06C: addi x21,x15,0 */
    0x00040C13,  /* 070: addi x24,x8,0 */
    0xF9DFF0EF,  /* 074: jal x1,10 */
    0xFD9FF06F,  /* 078: jal x0,50 */
    0xFFC10113,  /* 07C: addi x2,x2,-4 */
    0x00112023,  /* 080: sw x1,0(x2) */
    0xFC1FF0EF,  /* 084: jal x1,44 */
};

static const uint32_t bio_blink2_c1_pins = 0x00000008u;
static const uint32_t bio_blink2_c1_arg_pins = 0x0u;

static const uint32_t bio_blink2_c1[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x08C000EF,  /* 004: jal x1,90 */
    0x00000013,  /* 008: addi x0,x0,0 */
    0x0000006F,  /* 00C: jal x0,c */
    0x000F8713,  /* 010: addi x14,x31,0 */
    0x00900793,  /* 014: addi x15,x0,9 */
    0x00879793,  /* 018: slli x15,x15,0x8 */
    0x04D78793,  /* 01C: addi x15,x15,77 */
    0x00879793,  /* 020: slli x15,x15,0x8 */
    0x0E078793,  /* 024: addi x15,x15,224 */
    0x00879793,  /* 028: slli x15,x15,0x8 */
    0x5A078793,  /* 02C: addi x15,x15,1440 */
    0x000AB6B7,  /* 030: lui x13,0xab */
    0x00F707B3,  /* 034: add x15,x14,x15 */
    0xE6068693,  /* 038: addi x13,x13,-416 */
    0x00D70733,  /* 03C: add x14,x14,x13 */
    0x000F8613,  /* 040: addi x12,x31,0 */
    0x40E60633,  /* 044: sub x12,x12,x14 */
    0x00261593,  /* 048: slli x11,x12,0x2 */
    0xFE05CAE3,  /* 04C: blt x11,x0,40 */
    0xFEF716E3,  /* 050: bne x14,x15,3c */
    0x00008067,  /* 054: jalr x0,0(x1) */
    0xFF810113,  /* 058: addi x2,x2,-8 */
    0x00112223,  /* 05C: sw x1,4(x2) */
    0x00812023,  /* 060: sw x8,0(x2) */
    0x00800413,  /* 064: addi x8,x0,8 */
    0x00040D13,  /* 068: addi x26,x8,0 */
    0x00040A93,  /* 06C: addi x21,x8,0 */
    0x00040C13,  /* 070: addi x24,x8,0 */
    0xF9DFF0EF,  /* 074: jal x1,10 */
    0x00040D13,  /* 078: addi x26,x8,0 */
    0x00000793,  /* 07C: addi x15,x0,0 */
    0x00078A93,  /* 080: addi x21,x15,0 */
    0x00040C13,  /* 084: addi x24,x8,0 */
    0xF89FF0EF,  /* 088: jal x1,10 */
    0xFD9FF06F,  /* 08C: jal x0,64 */
    0xFFC10113,  /* 090: addi x2,x2,-4 */
    0x00112023,  /* 094: sw x1,0(x2) */
    0xFC1FF0EF,  /* 098: jal x1,58 */
};

#endif
