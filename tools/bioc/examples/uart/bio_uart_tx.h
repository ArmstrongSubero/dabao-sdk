/*
 * bio_uart_tx.h: BIO core program built from uart_tx.c by bioc.py
 *
 * 23 words, 92 of 4096 bytes.
 */

#ifndef BIO_UART_TX_H
#define BIO_UART_TX_H

#include <stdint.h>

#define BIO_UART_TX_WORDS 23u

static const uint32_t bio_uart_tx[] = {
    0x00001137,  /* 000: lui x2,0x1 */
    0x008000EF,  /* 004: jal x1,c */
    0x0000006F,  /* 008: jal x0,8 */
    0x00080713,  /* 00C: addi x14,x16,0 */
    0x00070D13,  /* 010: addi x26,x14,0 */
    0x00070B13,  /* 014: addi x22,x14,0 */
    0x00070C13,  /* 018: addi x24,x14,0 */
    0xFFF74613,  /* 01C: xori x12,x14,-1 */
    0x00080793,  /* 020: addi x15,x16,0 */
    0x00179793,  /* 024: slli x15,x15,0x1 */
    0x1FE7F793,  /* 028: andi x15,x15,510 */
    0x2007E793,  /* 02C: ori x15,x15,512 */
    0x00A00693,  /* 030: addi x13,x0,10 */
    0x00000A13,  /* 034: addi x20,x0,0 */
    0x0017F593,  /* 038: andi x11,x15,1 */
    0x00058C63,  /* 03C: beq x11,x0,54 */
    0x00070B13,  /* 040: addi x22,x14,0 */
    0xFFF68693,  /* 044: addi x13,x13,-1 */
    0x0017D793,  /* 048: srli x15,x15,0x1 */
    0xFE0694E3,  /* 04C: bne x13,x0,34 */
    0xFD1FF06F,  /* 050: jal x0,20 */
    0x00060B93,  /* 054: addi x23,x12,0 */
    0xFEDFF06F,  /* 058: jal x0,44 */
};

#endif
