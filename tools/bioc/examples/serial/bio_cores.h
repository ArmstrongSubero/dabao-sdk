/*
 * bio_cores.h: BIO core programs built from main.c by bioc.py
 */

#ifndef BIO_CORES_H
#define BIO_CORES_H

#include <stdint.h>

static const uint32_t bio_uart_tx_c0_pins = 0x00000000u;
static const uint32_t bio_uart_tx_c0_arg_pins = 0x1u;

static const uint32_t bio_uart_tx_c0[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x05C000EF,  /* 004: jal x1,60 */
    0x0000006F,  /* 008: jal x0,8 */
    0x00100793,  /* 00C: addi x15,x0,1 */
    0x00A79533,  /* 010: sll x10,x15,x10 */
    0x00050D13,  /* 014: addi x26,x10,0 */
    0x00050A93,  /* 018: addi x21,x10,0 */
    0x00050C13,  /* 01C: addi x24,x10,0 */
    0x00080793,  /* 020: addi x15,x16,0 */
    0x00179793,  /* 024: slli x15,x15,0x1 */
    0x1FE7F793,  /* 028: andi x15,x15,510 */
    0x2007E793,  /* 02C: ori x15,x15,512 */
    0x00A00713,  /* 030: addi x14,x0,10 */
    0x00000A13,  /* 034: addi x20,x0,0 */
    0x0017F693,  /* 038: andi x13,x15,1 */
    0x00050D13,  /* 03C: addi x26,x10,0 */
    0x00068463,  /* 040: beq x13,x0,48 */
    0x00050693,  /* 044: addi x13,x10,0 */
    0x00068A93,  /* 048: addi x21,x13,0 */
    0x00050C13,  /* 04C: addi x24,x10,0 */
    0xFFF70713,  /* 050: addi x14,x14,-1 */
    0x0017D793,  /* 054: srli x15,x15,0x1 */
    0xFC071EE3,  /* 058: bne x14,x0,34 */
    0xFC5FF06F,  /* 05C: jal x0,20 */
    0xFFC10113,  /* 060: addi x2,x2,-4 */
    0x00112023,  /* 064: sw x1,0(x2) */
    0x00080513,  /* 068: addi x10,x16,0 */
    0xFA1FF0EF,  /* 06C: jal x1,c */
};

static const uint32_t bio_uart_rx_c1_pins = 0x00000000u;
static const uint32_t bio_uart_rx_c1_arg_pins = 0x1u;

static const uint32_t bio_uart_rx_c1[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x0C4000EF,  /* 004: jal x1,c8 */
    0x0000006F,  /* 008: jal x0,8 */
    0x0015D693,  /* 00C: srli x13,x11,0x1 */
    0x00100713,  /* 010: addi x14,x0,1 */
    0x00B686B3,  /* 014: add x13,x13,x11 */
    0x00359293,  /* 018: slli x5,x11,0x3 */
    0x00A71733,  /* 01C: sll x14,x14,x10 */
    0x00D282B3,  /* 020: add x5,x5,x13 */
    0x000A8793,  /* 024: addi x15,x21,0 */
    0x00F777B3,  /* 028: and x15,x14,x15 */
    0xFE078CE3,  /* 02C: beq x15,x0,24 */
    0xFF810113,  /* 030: addi x2,x2,-8 */
    0x00812223,  /* 034: sw x8,4(x2) */
    0x00912023,  /* 038: sw x9,0(x2) */
    0x0100006F,  /* 03C: jal x0,4c */
    0x000A8793,  /* 040: addi x15,x21,0 */
    0x00F777B3,  /* 044: and x15,x14,x15 */
    0xFE078CE3,  /* 048: beq x15,x0,40 */
    0x000A8793,  /* 04C: addi x15,x21,0 */
    0x00F777B3,  /* 050: and x15,x14,x15 */
    0xFE079CE3,  /* 054: bne x15,x0,4c */
    0x000F8613,  /* 058: addi x12,x31,0 */
    0x00000313,  /* 05C: addi x6,x0,0 */
    0x00C683B3,  /* 060: add x7,x13,x12 */
    0x000F8413,  /* 064: addi x8,x31,0 */
    0x40740433,  /* 068: sub x8,x8,x7 */
    0x00241493,  /* 06C: slli x9,x8,0x2 */
    0xFE04CAE3,  /* 070: blt x9,x0,64 */
    0x000A8413,  /* 074: addi x8,x21,0 */
    0x00A45433,  /* 078: srl x8,x8,x10 */
    0x00147413,  /* 07C: andi x8,x8,1 */
    0x00641433,  /* 080: sll x8,x8,x6 */
    0x0087E7B3,  /* 084: or x15,x15,x8 */
    0x00130313,  /* 088: addi x6,x6,1 */
    0x00800413,  /* 08C: addi x8,x0,8 */
    0x00B383B3,  /* 090: add x7,x7,x11 */
    0xFC8318E3,  /* 094: bne x6,x8,64 */
    0x00C28633,  /* 098: add x12,x5,x12 */
    0x000F8313,  /* 09C: addi x6,x31,0 */
    0x40C30333,  /* 0A0: sub x6,x6,x12 */
    0x00231393,  /* 0A4: slli x7,x6,0x2 */
    0xFE03CAE3,  /* 0A8: blt x7,x0,9c */
    0x000A8613,  /* 0AC: addi x12,x21,0 */
    0x00C77633,  /* 0B0: and x12,x14,x12 */
    0xF80606E3,  /* 0B4: beq x12,x0,40 */
    0x00078993,  /* 0B8: addi x19,x15,0 */
    0x002007B7,  /* 0BC: lui x15,0x200 */
    0x00078E13,  /* 0C0: addi x28,x15,0 */
    0xF7DFF06F,  /* 0C4: jal x0,40 */
    0xFFC10113,  /* 0C8: addi x2,x2,-4 */
    0x00112023,  /* 0CC: sw x1,0(x2) */
    0x00088513,  /* 0D0: addi x10,x17,0 */
    0x00088593,  /* 0D4: addi x11,x17,0 */
    0xF35FF0EF,  /* 0D8: jal x1,c */
};

#endif
