/*
 * bio_uart_rx.h: BIO core program built from uart_rx.c by bioc.py
 *
 * 54 words, 216 of 4096 bytes.
 */

#ifndef BIO_UART_RX_H
#define BIO_UART_RX_H

#include <stdint.h>

#define BIO_UART_RX_WORDS 54u

static const uint32_t bio_uart_rx[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x008000EF,  /* 004: jal x1,c */
    0x0000006F,  /* 008: jal x0,8 */
    0xFF310113,  /* 00C: addi x2,x2,-13 */
    0x00110113,  /* 010: addi x2,x2,1 */
    0x00812423,  /* 014: sw x8,8(x2) */
    0x00912223,  /* 018: sw x9,4(x2) */
    0x00098613,  /* 01C: addi x12,x19,0 */
    0x00098693,  /* 020: addi x13,x19,0 */
    0x0016D793,  /* 024: srli x15,x13,0x1 */
    0x00D787B3,  /* 028: add x15,x15,x13 */
    0x00F12023,  /* 02C: sw x15,0(x2) */
    0x04000793,  /* 030: addi x15,x0,64 */
    0x00879793,  /* 034: slli x15,x15,0x8 */
    0x00879793,  /* 038: slli x15,x15,0x8 */
    0x00879793,  /* 03C: slli x15,x15,0x8 */
    0xFFF78493,  /* 040: addi x9,x15,-1 */
    0x00369393,  /* 044: slli x7,x13,0x3 */
    0x00800413,  /* 048: addi x8,x0,8 */
    0x000A8793,  /* 04C: addi x15,x21,0 */
    0x00F677B3,  /* 050: and x15,x12,x15 */
    0xFE078CE3,  /* 054: beq x15,x0,4c */
    0x000A8713,  /* 058: addi x14,x21,0 */
    0x00E67733,  /* 05C: and x14,x12,x14 */
    0xFE071CE3,  /* 060: bne x14,x0,58 */
    0x000F8793,  /* 064: addi x15,x31,0 */
    0x00012583,  /* 068: lw x11,0(x2) */
    0x0097F7B3,  /* 06C: and x15,x15,x9 */
    0x00F587B3,  /* 070: add x15,x11,x15 */
    0x00078513,  /* 074: addi x10,x15,0 */
    0x00000593,  /* 078: addi x11,x0,0 */
    0x000F8313,  /* 07C: addi x6,x31,0 */
    0x40A30333,  /* 080: sub x6,x6,x10 */
    0x00231293,  /* 084: slli x5,x6,0x2 */
    0xFE02CAE3,  /* 088: blt x5,x0,7c */
    0x000A8313,  /* 08C: addi x6,x21,0 */
    0x00667333,  /* 090: and x6,x12,x6 */
    0x00030863,  /* 094: beq x6,x0,a4 */
    0x00100313,  /* 098: addi x6,x0,1 */
    0x00B31333,  /* 09C: sll x6,x6,x11 */
    0x00676733,  /* 0A0: or x14,x14,x6 */
    0x00158593,  /* 0A4: addi x11,x11,1 */
    0x00D50533,  /* 0A8: add x10,x10,x13 */
    0xFC8598E3,  /* 0AC: bne x11,x8,7c */
    0x00F387B3,  /* 0B0: add x15,x7,x15 */
    0x000F8593,  /* 0B4: addi x11,x31,0 */
    0x40F585B3,  /* 0B8: sub x11,x11,x15 */
    0x00259513,  /* 0BC: slli x10,x11,0x2 */
    0xFE054AE3,  /* 0C0: blt x10,x0,b4 */
    0x000A8793,  /* 0C4: addi x15,x21,0 */
    0x00F677B3,  /* 0C8: and x15,x12,x15 */
    0xF80780E3,  /* 0CC: beq x15,x0,4c */
    0x00070893,  /* 0D0: addi x17,x14,0 */
    0xF75FF06F,  /* 0D4: jal x0,48 */
};

#endif
