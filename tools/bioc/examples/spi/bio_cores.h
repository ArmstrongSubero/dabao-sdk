/*
 * bio_cores.h: BIO core programs built from main.c by bioc.py
 */

#ifndef BIO_CORES_H
#define BIO_CORES_H

#include <stdint.h>

static const uint32_t bio_spi_c0_pins = 0x00000000u;
static const uint32_t bio_spi_c0_arg_pins = 0x7u;

static const uint32_t bio_spi_c0[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x09C000EF,  /* 004: jal x1,a0 */
    0x0000006F,  /* 008: jal x0,8 */
    0x00100793,  /* 00C: addi x15,x0,1 */
    0x00A79533,  /* 010: sll x10,x15,x10 */
    0x00050D13,  /* 014: addi x26,x10,0 */
    0x00000713,  /* 018: addi x14,x0,0 */
    0x00070A93,  /* 01C: addi x21,x14,0 */
    0x00050C13,  /* 020: addi x24,x10,0 */
    0x001002B7,  /* 024: lui x5,0x100 */
    0x00B795B3,  /* 028: sll x11,x15,x11 */
    0x00080313,  /* 02C: addi x6,x16,0 */
    0x00800693,  /* 030: addi x13,x0,8 */
    0x00000793,  /* 034: addi x15,x0,0 */
    0x00058D13,  /* 038: addi x26,x11,0 */
    0x08037713,  /* 03C: andi x14,x6,128 */
    0x00070463,  /* 040: beq x14,x0,48 */
    0x00058713,  /* 044: addi x14,x11,0 */
    0x00070A93,  /* 048: addi x21,x14,0 */
    0x00058C13,  /* 04C: addi x24,x11,0 */
    0x00131313,  /* 050: slli x6,x6,0x1 */
    0x00000A13,  /* 054: addi x20,x0,0 */
    0x00050D13,  /* 058: addi x26,x10,0 */
    0x00050A93,  /* 05C: addi x21,x10,0 */
    0x00050C13,  /* 060: addi x24,x10,0 */
    0x00179793,  /* 064: slli x15,x15,0x1 */
    0x000A8713,  /* 068: addi x14,x21,0 */
    0x00C75733,  /* 06C: srl x14,x14,x12 */
    0x00177713,  /* 070: andi x14,x14,1 */
    0x00F767B3,  /* 074: or x15,x14,x15 */
    0x00000A13,  /* 078: addi x20,x0,0 */
    0x00050D13,  /* 07C: addi x26,x10,0 */
    0x00000713,  /* 080: addi x14,x0,0 */
    0x00070A93,  /* 084: addi x21,x14,0 */
    0x00050C13,  /* 088: addi x24,x10,0 */
    0xFFF68693,  /* 08C: addi x13,x13,-1 */
    0xFA0694E3,  /* 090: bne x13,x0,38 */
    0x00078913,  /* 094: addi x18,x15,0 */
    0x00028E13,  /* 098: addi x28,x5,0 */
    0xF91FF06F,  /* 09C: jal x0,2c */
    0xFFC10113,  /* 0A0: addi x2,x2,-4 */
    0x00112023,  /* 0A4: sw x1,0(x2) */
    0x00080513,  /* 0A8: addi x10,x16,0 */
    0x00080593,  /* 0AC: addi x11,x16,0 */
    0x00080613,  /* 0B0: addi x12,x16,0 */
    0xF59FF0EF,  /* 0B4: jal x1,c */
};

#endif
