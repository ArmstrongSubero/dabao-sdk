/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * UART receiver on BIO core 0, bytes arrive in FIFO 1
 * Used for the GPS module, since the console has the UART.
 */

#ifndef BIO_UART_RX_H
#define BIO_UART_RX_H

#include "bao.h"
#include "hardware/bio.h"

static const uint32_t bio_uart_rx_code[] = {
    0x00080193,  /* 000: addi x3,x16,0 */
    0x00080293,  /* 004: addi x5,x16,0 */
    0x000A8793,  /* 008: addi x15,x21,0 */
    0x0037F7B3,  /* 00C: and x15,x15,x3 */
    0xFE078CE3,  /* 010: beq x15,x0,8 <high> */
    0x000A8793,  /* 014: addi x15,x21,0 */
    0x0037F7B3,  /* 018: and x15,x15,x3 */
    0xFE079CE3,  /* 01C: bne x15,x0,14 <hunt> */
    0x000F8313,  /* 020: addi x6,x31,0 */
    0x0012D793,  /* 024: srli x15,x5,0x1 */
    0x00F30333,  /* 028: add x6,x6,x15 */
    0x00000613,  /* 02C: addi x12,x0,0 */
    0x00800393,  /* 030: addi x7,x0,8 */
    0x028000EF,  /* 034: jal x1,5c <raw> */
    0x00165613,  /* 038: srli x12,x12,0x1 */
    0x00741413,  /* 03C: slli x8,x8,0x7 */
    0x00866633,  /* 040: or x12,x12,x8 */
    0xFFF38393,  /* 044: addi x7,x7,-1 */
    0xFE0396E3,  /* 048: bne x7,x0,34 <next> */
    0x010000EF,  /* 04C: jal x1,5c <raw> */
    0xFA040CE3,  /* 050: beq x8,x0,8 <high> */
    0x00060893,  /* 054: addi x17,x12,0 */
    0xFBDFF06F,  /* 058: jal x0,14 <hunt> */
    0x00530333,  /* 05C: add x6,x6,x5 */
    0x000F8793,  /* 060: addi x15,x31,0 */
    0x406787B3,  /* 064: sub x15,x15,x6 */
    0x00279793,  /* 068: slli x15,x15,0x2 */
    0xFE07CAE3,  /* 06C: blt x15,x0,60 <raw1> */
    0x000A8413,  /* 070: addi x8,x21,0 */
    0x00347433,  /* 074: and x8,x8,x3 */
    0x00803433,  /* 078: sltu x8,x0,x8 */
    0x00008067,  /* 07C: jalr x0,0(x1) */
};

static inline void bio_uart_rx_init(uint32_t rx_bio_pin, uint32_t baud)
{
    bio_init(FCLK_HZ);
    bio_load_code_words(0, bio_uart_rx_code,
                        sizeof(bio_uart_rx_code) / 4u);
    bio_map_pin(rx_bio_pin);
    bio_start_cores(0x1);

    bio_push_fifo0(1u << rx_bio_pin);
    bio_push_fifo0(FCLK_HZ / baud);
}

static inline int bio_uart_rx_ready(void)
{
    return bio_fifo_level(1) != 0u;
}

static inline uint8_t bio_uart_rx_get(void)
{
    return (uint8_t)bio_pop_fifo1();
}

#endif
