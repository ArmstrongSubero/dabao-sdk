/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * CAN 2.0A controller on two BIO cores
 * Core 0 transmits, core 1 receives, standard data frames only.
 *
 * Lost arbitration and failed frames are sent again, up to
 * BIO_CAN_RETRIES times. Bus off is at 256 transmit errors.
 * BIO_CAN_CLASSIC builds without retries and error flags.
 *
 * The receive FIFO holds three frames. If the main loop can be busy for
 * longer, call bio_can_service() from a 4 kHz timer interrupt and read
 * with bio_can_get(). Senders still have to empty it with
 * bio_can_receive().
 *
 * No extended ids, remote frames, overload frames or resync in a frame.
 *
 * Wiring (SN65HVD230 board, 3.3 V)
 *   tx pin --> CTX (D)
 *   rx pin <-- CRX (R)
 *
 * Sources are in src/bao1x/hardware_bio_can/bio, built with
 *   python3 tools/bio_build.py src/bao1x/hardware_bio_can/bio/can_tx.s bio_can_tx_code
 */

#ifndef BIO_CAN_H
#define BIO_CAN_H

#include "bao.h"
#include "hardware/bio.h"

#define BIO_CAN_OK          0u
#define BIO_CAN_NO_ACK      1u
#define BIO_CAN_LOST        2u
#define BIO_CAN_BIT_ERROR   3u
#define BIO_CAN_BUS_OFF     4u
#define BIO_CAN_TIMEOUT     0xFFu

/* Extra tries after a failed frame, and after a lost arbitration */
#ifndef BIO_CAN_RETRIES
#define BIO_CAN_RETRIES     2u
#endif
#ifndef BIO_CAN_ARB_RETRIES
#define BIO_CAN_ARB_RETRIES 3u
#endif

static uint32_t bio_can_bitrate __attribute__((unused));
static uint32_t bio_can_tec __attribute__((unused));
static uint32_t bio_can_retries __attribute__((unused));
static uint32_t bio_can_arb_lost __attribute__((unused));
static uint32_t bio_can_bus_off_count __attribute__((unused));
static uint64_t bio_can_bus_off_until __attribute__((unused));

typedef struct {
    uint32_t id;
    uint32_t dlc;
    uint32_t rtr;
    uint8_t data[8];
} bio_can_frame_t;

static const uint32_t bio_can_tx_code[] = {
    0x00080213,  /* 000: addi x4,x16,0 */
    0x00080293,  /* 004: addi x5,x16,0 */
    0x00020D13,  /* 008: addi x26,x4,0 */
    0x00020A93,  /* 00C: addi x21,x4,0 */
    0x00020C13,  /* 010: addi x24,x4,0 */
    0x00080613,  /* 014: addi x12,x16,0 */
    0x00080693,  /* 018: addi x13,x16,0 */
    0x00080713,  /* 01C: addi x14,x16,0 */
    0x02C00393,  /* 020: addi x7,x0,44 */
    0x00000A13,  /* 024: addi x20,x0,0 */
    0x000A8793,  /* 028: addi x15,x21,0 */
    0x0057F7B3,  /* 02C: and x15,x15,x5 */
    0xFE0788E3,  /* 030: beq x15,x0,20 <idle> */
    0xFFF38393,  /* 034: addi x7,x7,-1 */
    0xFE0396E3,  /* 038: bne x7,x0,24 <idle1> */
    0x00100E13,  /* 03C: addi x28,x0,1 */
    0x00000493,  /* 040: addi x9,x0,0 */
    0x00200513,  /* 044: addi x10,x0,2 */
    0x00000593,  /* 048: addi x11,x0,0 */
    0x00070313,  /* 04C: addi x6,x14,0 */
    0x01300393,  /* 050: addi x7,x0,19 */
    0x064001EF,  /* 054: jal x3,b8 <field> */
    0x00F77713,  /* 058: andi x14,x14,15 */
    0x02070A63,  /* 05C: beq x14,x0,90 <crc> */
    0x00070393,  /* 060: addi x7,x14,0 */
    0x00500793,  /* 064: addi x15,x0,5 */
    0x00F3E463,  /* 068: bltu x7,x15,70 <d1> */
    0x00400393,  /* 06C: addi x7,x0,4 */
    0x40770733,  /* 070: sub x14,x14,x7 */
    0x00339393,  /* 074: slli x7,x7,0x3 */
    0x00060313,  /* 078: addi x6,x12,0 */
    0x03C001EF,  /* 07C: jal x3,b8 <field> */
    0x00070863,  /* 080: beq x14,x0,90 <crc> */
    0x00371393,  /* 084: slli x7,x14,0x3 */
    0x00068313,  /* 088: addi x6,x13,0 */
    0x02C001EF,  /* 08C: jal x3,b8 <field> */
    0x01149313,  /* 090: slli x6,x9,0x11 */
    0x00F00393,  /* 094: addi x7,x0,15 */
    0x020001EF,  /* 098: jal x3,b8 <field> */
    0x00100413,  /* 09C: addi x8,x0,1 */
    0x08C000EF,  /* 0A0: jal x1,12c <emit> */
    0x0A879A63,  /* 0A4: bne x15,x8,158 <err> */
    0x084000EF,  /* 0A8: jal x1,12c <emit> */
    0x00100E93,  /* 0AC: addi x29,x0,1 */
    0x00078893,  /* 0B0: addi x17,x15,0 */
    0xF61FF06F,  /* 0B4: jal x0,14 <frame> */
    0x01F35413,  /* 0B8: srli x8,x6,0x1f */
    0x00131313,  /* 0BC: slli x6,x6,0x1 */
    0x0100016F,  /* 0C0: jal x2,d0 <sbit> */
    0xFFF38393,  /* 0C4: addi x7,x7,-1 */
    0xFE0398E3,  /* 0C8: bne x7,x0,b8 <field> */
    0x00018067,  /* 0CC: jalr x0,0(x3) */
    0x00E4D793,  /* 0D0: srli x15,x9,0xe */
    0x0087C7B3,  /* 0D4: xor x15,x15,x8 */
    0x0017F793,  /* 0D8: andi x15,x15,1 */
    0x00149493,  /* 0DC: slli x9,x9,0x1 */
    0x00078863,  /* 0E0: beq x15,x0,f0 <sbit1> */
    0x000047B7,  /* 0E4: lui x15,0x4 */
    0x59978793,  /* 0E8: addi x15,x15,1433 */
    0x00F4C4B3,  /* 0EC: xor x9,x9,x15 */
    0x03C000EF,  /* 0F0: jal x1,12c <emit> */
    0x06879263,  /* 0F4: bne x15,x8,158 <err> */
    0x00A40463,  /* 0F8: beq x8,x10,100 <same> */
    0x00000593,  /* 0FC: addi x11,x0,0 */
    0x00158593,  /* 100: addi x11,x11,1 */
    0x00040513,  /* 104: addi x10,x8,0 */
    0x00500793,  /* 108: addi x15,x0,5 */
    0x00F59C63,  /* 10C: bne x11,x15,124 <sbit2> */
    0x00144413,  /* 110: xori x8,x8,1 */
    0x018000EF,  /* 114: jal x1,12c <emit> */
    0x04879063,  /* 118: bne x15,x8,158 <err> */
    0x00040513,  /* 11C: addi x10,x8,0 */
    0x00100593,  /* 120: addi x11,x0,1 */
    0x00010067,  /* 124: jalr x0,0(x2) */
    0x00000013,  /* 128: addi x0,x0,0 */
    0x408007B3,  /* 12C: sub x15,x0,x8 */
    0x0047F7B3,  /* 130: and x15,x15,x4 */
    0x00000A13,  /* 134: addi x20,x0,0 */
    0x00078A93,  /* 138: addi x21,x15,0 */
    0x00000A13,  /* 13C: addi x20,x0,0 */
    0x00000A13,  /* 140: addi x20,x0,0 */
    0x00000A13,  /* 144: addi x20,x0,0 */
    0x000A8793,  /* 148: addi x15,x21,0 */
    0x0057F7B3,  /* 14C: and x15,x15,x5 */
    0x00F037B3,  /* 150: sltu x15,x0,x15 */
    0x00008067,  /* 154: jalr x0,0(x1) */
    0x00020A93,  /* 158: addi x21,x4,0 */
    0x00100E93,  /* 15C: addi x29,x0,1 */
    0x00300793,  /* 160: addi x15,x0,3 */
    0x408787B3,  /* 164: sub x15,x15,x8 */
    0x00078893,  /* 168: addi x17,x15,0 */
    0xEA9FF06F,  /* 16C: jal x0,14 <frame> */
};

#ifdef BIO_CAN_CLASSIC

static const uint32_t bio_can_rx_code[] = {
    0x00098193,  /* 000: addi x3,x19,0 */
    0x00098213,  /* 004: addi x4,x19,0 */
    0x00098293,  /* 008: addi x5,x19,0 */
    0x00020D13,  /* 00C: addi x26,x4,0 */
    0x00329613,  /* 010: slli x12,x5,0x3 */
    0x40560633,  /* 014: sub x12,x12,x5 */
    0x000F8313,  /* 018: addi x6,x31,0 */
    0x000A8793,  /* 01C: addi x15,x21,0 */
    0x0037F7B3,  /* 020: and x15,x15,x3 */
    0xFE078AE3,  /* 024: beq x15,x0,18 <idle0> */
    0x000F8793,  /* 028: addi x15,x31,0 */
    0x406787B3,  /* 02C: sub x15,x15,x6 */
    0x40C787B3,  /* 030: sub x15,x15,x12 */
    0x00279793,  /* 034: slli x15,x15,0x2 */
    0xFE07C2E3,  /* 038: blt x15,x0,1c <idle1> */
    0x000A8793,  /* 03C: addi x15,x21,0 */
    0x0037F7B3,  /* 040: and x15,x15,x3 */
    0xFE079CE3,  /* 044: bne x15,x0,3c <hunt> */
    0x000F8313,  /* 048: addi x6,x31,0 */
    0x000F0793,  /* 04C: addi x15,x30,0 */
    0x0017F793,  /* 050: andi x15,x15,1 */
    0xFA079EE3,  /* 054: bne x15,x0,10 <idle> */
    0x0022D793,  /* 058: srli x15,x5,0x2 */
    0x40F30333,  /* 05C: sub x6,x6,x15 */
    0x190000EF,  /* 060: jal x1,1f0 <raw> */
    0xFA0416E3,  /* 064: bne x8,x0,10 <idle> */
    0x00000493,  /* 068: addi x9,x0,0 */
    0x00000513,  /* 06C: addi x10,x0,0 */
    0x00100593,  /* 070: addi x11,x0,1 */
    0x00000613,  /* 074: addi x12,x0,0 */
    0x01200393,  /* 078: addi x7,x0,18 */
    0x10C0076F,  /* 07C: jal x14,188 <field> */
    0x00060693,  /* 080: addi x13,x12,0 */
    0x0206F793,  /* 084: andi x15,x13,32 */
    0xF80794E3,  /* 088: bne x15,x0,10 <idle> */
    0x7E002023,  /* 08C: sw x0,2016(x0) */
    0x7E002223,  /* 090: sw x0,2020(x0) */
    0x0406F793,  /* 094: andi x15,x13,64 */
    0x08079863,  /* 098: bne x15,x0,128 <crc> */
    0x00F6F393,  /* 09C: andi x7,x13,15 */
    0x00900793,  /* 0A0: addi x15,x0,9 */
    0x00F3E463,  /* 0A4: bltu x7,x15,ac <len> */
    0x00800393,  /* 0A8: addi x7,x0,8 */
    0x7E702423,  /* 0AC: sw x7,2024(x0) */
    0x06038C63,  /* 0B0: beq x7,x0,128 <crc> */
    0x00500793,  /* 0B4: addi x15,x0,5 */
    0x00F3E463,  /* 0B8: bltu x7,x15,c0 <c1> */
    0x00400393,  /* 0BC: addi x7,x0,4 */
    0x00339393,  /* 0C0: slli x7,x7,0x3 */
    0x00000613,  /* 0C4: addi x12,x0,0 */
    0x0C00076F,  /* 0C8: jal x14,188 <field> */
    0x7E802383,  /* 0CC: lw x7,2024(x0) */
    0x00500793,  /* 0D0: addi x15,x0,5 */
    0x00F3E463,  /* 0D4: bltu x7,x15,dc <c2> */
    0x00400393,  /* 0D8: addi x7,x0,4 */
    0x00339393,  /* 0DC: slli x7,x7,0x3 */
    0x02000793,  /* 0E0: addi x15,x0,32 */
    0x407787B3,  /* 0E4: sub x15,x15,x7 */
    0x00F61633,  /* 0E8: sll x12,x12,x15 */
    0x7EC02023,  /* 0EC: sw x12,2016(x0) */
    0x7E802383,  /* 0F0: lw x7,2024(x0) */
    0x00500793,  /* 0F4: addi x15,x0,5 */
    0x02F3E863,  /* 0F8: bltu x7,x15,128 <crc> */
    0xFFC38393,  /* 0FC: addi x7,x7,-4 */
    0x7E702623,  /* 100: sw x7,2028(x0) */
    0x00339393,  /* 104: slli x7,x7,0x3 */
    0x00000613,  /* 108: addi x12,x0,0 */
    0x07C0076F,  /* 10C: jal x14,188 <field> */
    0x7EC02383,  /* 110: lw x7,2028(x0) */
    0x00339393,  /* 114: slli x7,x7,0x3 */
    0x02000793,  /* 118: addi x15,x0,32 */
    0x407787B3,  /* 11C: sub x15,x15,x7 */
    0x00F61633,  /* 120: sll x12,x12,x15 */
    0x7EC02223,  /* 124: sw x12,2020(x0) */
    0x00000613,  /* 128: addi x12,x0,0 */
    0x00F00393,  /* 12C: addi x7,x0,15 */
    0x0580076F,  /* 130: jal x14,188 <field> */
    0x01149793,  /* 134: slli x15,x9,0x11 */
    0xEC079CE3,  /* 138: bne x15,x0,10 <idle> */
    0x00500793,  /* 13C: addi x15,x0,5 */
    0x00F59663,  /* 140: bne x11,x15,14c <delim> */
    0x0AC000EF,  /* 144: jal x1,1f0 <raw> */
    0x00000013,  /* 148: addi x0,x0,0 */
    0x0A4000EF,  /* 14C: jal x1,1f0 <raw> */
    0xEC0400E3,  /* 150: beq x8,x0,10 <idle> */
    0x0022D793,  /* 154: srli x15,x5,0x2 */
    0x00F30333,  /* 158: add x6,x6,x15 */
    0x0B8000EF,  /* 15C: jal x1,214 <until> */
    0x00000A93,  /* 160: addi x21,x0,0 */
    0x00530333,  /* 164: add x6,x6,x5 */
    0x0AC000EF,  /* 168: jal x1,214 <until> */
    0x00020A93,  /* 16C: addi x21,x4,0 */
    0x00068913,  /* 170: addi x18,x13,0 */
    0x7E002783,  /* 174: lw x15,2016(x0) */
    0x00078913,  /* 178: addi x18,x15,0 */
    0x7E402783,  /* 17C: lw x15,2020(x0) */
    0x00078913,  /* 180: addi x18,x15,0 */
    0xE8DFF06F,  /* 184: jal x0,10 <idle> */
    0x0180016F,  /* 188: jal x2,1a0 <bit> */
    0x00161613,  /* 18C: slli x12,x12,0x1 */
    0x00866633,  /* 190: or x12,x12,x8 */
    0xFFF38393,  /* 194: addi x7,x7,-1 */
    0xFE0398E3,  /* 198: bne x7,x0,188 <field> */
    0x00070067,  /* 19C: jalr x0,0(x14) */
    0x00500793,  /* 1A0: addi x15,x0,5 */
    0x00F59A63,  /* 1A4: bne x11,x15,1b8 <bit1> */
    0x048000EF,  /* 1A8: jal x1,1f0 <raw> */
    0xE6A402E3,  /* 1AC: beq x8,x10,10 <idle> */
    0x00040513,  /* 1B0: addi x10,x8,0 */
    0x00100593,  /* 1B4: addi x11,x0,1 */
    0x038000EF,  /* 1B8: jal x1,1f0 <raw> */
    0x00A40463,  /* 1BC: beq x8,x10,1c4 <bit2> */
    0x00000593,  /* 1C0: addi x11,x0,0 */
    0x00158593,  /* 1C4: addi x11,x11,1 */
    0x00040513,  /* 1C8: addi x10,x8,0 */
    0x00E4D793,  /* 1CC: srli x15,x9,0xe */
    0x0087C7B3,  /* 1D0: xor x15,x15,x8 */
    0x0017F793,  /* 1D4: andi x15,x15,1 */
    0x00149493,  /* 1D8: slli x9,x9,0x1 */
    0x00078863,  /* 1DC: beq x15,x0,1ec <bit3> */
    0x000047B7,  /* 1E0: lui x15,0x4 */
    0x59978793,  /* 1E4: addi x15,x15,1433 */
    0x00F4C4B3,  /* 1E8: xor x9,x9,x15 */
    0x00010067,  /* 1EC: jalr x0,0(x2) */
    0x00530333,  /* 1F0: add x6,x6,x5 */
    0x000F8793,  /* 1F4: addi x15,x31,0 */
    0x406787B3,  /* 1F8: sub x15,x15,x6 */
    0x00279793,  /* 1FC: slli x15,x15,0x2 */
    0xFE07CAE3,  /* 200: blt x15,x0,1f4 <raw1> */
    0x000A8413,  /* 204: addi x8,x21,0 */
    0x00347433,  /* 208: and x8,x8,x3 */
    0x00803433,  /* 20C: sltu x8,x0,x8 */
    0x00008067,  /* 210: jalr x0,0(x1) */
    0x000F8793,  /* 214: addi x15,x31,0 */
    0x406787B3,  /* 218: sub x15,x15,x6 */
    0x00279793,  /* 21C: slli x15,x15,0x2 */
    0xFE07CAE3,  /* 220: blt x15,x0,214 <until> */
    0x00008067,  /* 224: jalr x0,0(x1) */
};

#else

static const uint32_t bio_can_rx_code[] = {
    0x00098193,  /* 000: addi x3,x19,0 */
    0x00098213,  /* 004: addi x4,x19,0 */
    0x00098293,  /* 008: addi x5,x19,0 */
    0x00020D13,  /* 00C: addi x26,x4,0 */
    0x7C002023,  /* 010: sw x0,1984(x0) */
    0x00329613,  /* 014: slli x12,x5,0x3 */
    0x40560633,  /* 018: sub x12,x12,x5 */
    0x000F8313,  /* 01C: addi x6,x31,0 */
    0x000A8793,  /* 020: addi x15,x21,0 */
    0x0037F7B3,  /* 024: and x15,x15,x3 */
    0xFE078AE3,  /* 028: beq x15,x0,1c <idle0> */
    0x000F8793,  /* 02C: addi x15,x31,0 */
    0x406787B3,  /* 030: sub x15,x15,x6 */
    0x40C787B3,  /* 034: sub x15,x15,x12 */
    0x00279793,  /* 038: slli x15,x15,0x2 */
    0xFE07C2E3,  /* 03C: blt x15,x0,20 <idle1> */
    0x000A8793,  /* 040: addi x15,x21,0 */
    0x0037F7B3,  /* 044: and x15,x15,x3 */
    0xFE079CE3,  /* 048: bne x15,x0,40 <hunt> */
    0x000F8313,  /* 04C: addi x6,x31,0 */
    0x0022D793,  /* 050: srli x15,x5,0x2 */
    0x40F30333,  /* 054: sub x6,x6,x15 */
    0x1B0000EF,  /* 058: jal x1,208 <raw> */
    0xFA041CE3,  /* 05C: bne x8,x0,14 <idle> */
    0x00000493,  /* 060: addi x9,x0,0 */
    0x00000513,  /* 064: addi x10,x0,0 */
    0x00100593,  /* 068: addi x11,x0,1 */
    0x00000613,  /* 06C: addi x12,x0,0 */
    0x01200393,  /* 070: addi x7,x0,18 */
    0x12C0076F,  /* 074: jal x14,1a0 <field> */
    0x00060693,  /* 078: addi x13,x12,0 */
    0x0206F793,  /* 07C: andi x15,x13,32 */
    0xF8079AE3,  /* 080: bne x15,x0,14 <idle> */
    0x7E002023,  /* 084: sw x0,2016(x0) */
    0x7E002223,  /* 088: sw x0,2020(x0) */
    0x0406F793,  /* 08C: andi x15,x13,64 */
    0x08079863,  /* 090: bne x15,x0,120 <crc> */
    0x00F6F393,  /* 094: andi x7,x13,15 */
    0x00900793,  /* 098: addi x15,x0,9 */
    0x00F3E463,  /* 09C: bltu x7,x15,a4 <len> */
    0x00800393,  /* 0A0: addi x7,x0,8 */
    0x7E702423,  /* 0A4: sw x7,2024(x0) */
    0x06038C63,  /* 0A8: beq x7,x0,120 <crc> */
    0x00500793,  /* 0AC: addi x15,x0,5 */
    0x00F3E463,  /* 0B0: bltu x7,x15,b8 <c1> */
    0x00400393,  /* 0B4: addi x7,x0,4 */
    0x00339393,  /* 0B8: slli x7,x7,0x3 */
    0x00000613,  /* 0BC: addi x12,x0,0 */
    0x0E00076F,  /* 0C0: jal x14,1a0 <field> */
    0x7E802383,  /* 0C4: lw x7,2024(x0) */
    0x00500793,  /* 0C8: addi x15,x0,5 */
    0x00F3E463,  /* 0CC: bltu x7,x15,d4 <c2> */
    0x00400393,  /* 0D0: addi x7,x0,4 */
    0x00339393,  /* 0D4: slli x7,x7,0x3 */
    0x02000793,  /* 0D8: addi x15,x0,32 */
    0x407787B3,  /* 0DC: sub x15,x15,x7 */
    0x00F61633,  /* 0E0: sll x12,x12,x15 */
    0x7EC02023,  /* 0E4: sw x12,2016(x0) */
    0x7E802383,  /* 0E8: lw x7,2024(x0) */
    0x00500793,  /* 0EC: addi x15,x0,5 */
    0x02F3E863,  /* 0F0: bltu x7,x15,120 <crc> */
    0xFFC38393,  /* 0F4: addi x7,x7,-4 */
    0x7E702623,  /* 0F8: sw x7,2028(x0) */
    0x00339393,  /* 0FC: slli x7,x7,0x3 */
    0x00000613,  /* 100: addi x12,x0,0 */
    0x09C0076F,  /* 104: jal x14,1a0 <field> */
    0x7EC02383,  /* 108: lw x7,2028(x0) */
    0x00339393,  /* 10C: slli x7,x7,0x3 */
    0x02000793,  /* 110: addi x15,x0,32 */
    0x407787B3,  /* 114: sub x15,x15,x7 */
    0x00F61633,  /* 118: sll x12,x12,x15 */
    0x7EC02223,  /* 11C: sw x12,2020(x0) */
    0x00000613,  /* 120: addi x12,x0,0 */
    0x00F00393,  /* 124: addi x7,x0,15 */
    0x0780076F,  /* 128: jal x14,1a0 <field> */
    0x01149793,  /* 12C: slli x15,x9,0x11 */
    0x10079863,  /* 130: bne x15,x0,240 <eflag> */
    0x00500793,  /* 134: addi x15,x0,5 */
    0x00F59663,  /* 138: bne x11,x15,144 <delim> */
    0x0CC000EF,  /* 13C: jal x1,208 <raw> */
    0x00000013,  /* 140: addi x0,x0,0 */
    0x0C4000EF,  /* 144: jal x1,208 <raw> */
    0x0E040C63,  /* 148: beq x8,x0,240 <eflag> */
    0x000F0793,  /* 14C: addi x15,x30,0 */
    0x0017F793,  /* 150: andi x15,x15,1 */
    0xEC0790E3,  /* 154: bne x15,x0,14 <idle> */
    0x7C002783,  /* 158: lw x15,1984(x0) */
    0x00078663,  /* 15C: beq x15,x0,168 <good> */
    0xFFF78793,  /* 160: addi x15,x15,-1 */
    0x7CF02023,  /* 164: sw x15,1984(x0) */
    0x0022D793,  /* 168: srli x15,x5,0x2 */
    0x00F30333,  /* 16C: add x6,x6,x15 */
    0x0BC000EF,  /* 170: jal x1,22c <until> */
    0x00000A93,  /* 174: addi x21,x0,0 */
    0x00530333,  /* 178: add x6,x6,x5 */
    0x0B0000EF,  /* 17C: jal x1,22c <until> */
    0x00020A93,  /* 180: addi x21,x4,0 */
    0x00068913,  /* 184: addi x18,x13,0 */
    0x7E002783,  /* 188: lw x15,2016(x0) */
    0x00078913,  /* 18C: addi x18,x15,0 */
    0x7E402783,  /* 190: lw x15,2020(x0) */
    0x00078913,  /* 194: addi x18,x15,0 */
    0xE7DFF06F,  /* 198: jal x0,14 <idle> */
    0x00000013,  /* 19C: addi x0,x0,0 */
    0x0180016F,  /* 1A0: jal x2,1b8 <bit> */
    0x00161613,  /* 1A4: slli x12,x12,0x1 */
    0x00866633,  /* 1A8: or x12,x12,x8 */
    0xFFF38393,  /* 1AC: addi x7,x7,-1 */
    0xFE0398E3,  /* 1B0: bne x7,x0,1a0 <field> */
    0x00070067,  /* 1B4: jalr x0,0(x14) */
    0x00500793,  /* 1B8: addi x15,x0,5 */
    0x00F59A63,  /* 1BC: bne x11,x15,1d0 <bit1> */
    0x048000EF,  /* 1C0: jal x1,208 <raw> */
    0x06A40E63,  /* 1C4: beq x8,x10,240 <eflag> */
    0x00040513,  /* 1C8: addi x10,x8,0 */
    0x00100593,  /* 1CC: addi x11,x0,1 */
    0x038000EF,  /* 1D0: jal x1,208 <raw> */
    0x00A40463,  /* 1D4: beq x8,x10,1dc <bit2> */
    0x00000593,  /* 1D8: addi x11,x0,0 */
    0x00158593,  /* 1DC: addi x11,x11,1 */
    0x00040513,  /* 1E0: addi x10,x8,0 */
    0x00E4D793,  /* 1E4: srli x15,x9,0xe */
    0x0087C7B3,  /* 1E8: xor x15,x15,x8 */
    0x0017F793,  /* 1EC: andi x15,x15,1 */
    0x00149493,  /* 1F0: slli x9,x9,0x1 */
    0x00078863,  /* 1F4: beq x15,x0,204 <bit3> */
    0x000047B7,  /* 1F8: lui x15,0x4 */
    0x59978793,  /* 1FC: addi x15,x15,1433 */
    0x00F4C4B3,  /* 200: xor x9,x9,x15 */
    0x00010067,  /* 204: jalr x0,0(x2) */
    0x00530333,  /* 208: add x6,x6,x5 */
    0x000F8793,  /* 20C: addi x15,x31,0 */
    0x406787B3,  /* 210: sub x15,x15,x6 */
    0x00279793,  /* 214: slli x15,x15,0x2 */
    0xFE07CAE3,  /* 218: blt x15,x0,20c <raw1> */
    0x000A8413,  /* 21C: addi x8,x21,0 */
    0x00347433,  /* 220: and x8,x8,x3 */
    0x00803433,  /* 224: sltu x8,x0,x8 */
    0x00008067,  /* 228: jalr x0,0(x1) */
    0x000F8793,  /* 22C: addi x15,x31,0 */
    0x406787B3,  /* 230: sub x15,x15,x6 */
    0x00279793,  /* 234: slli x15,x15,0x2 */
    0xFE07CAE3,  /* 238: blt x15,x0,22c <until> */
    0x00008067,  /* 23C: jalr x0,0(x1) */
    0x000F0793,  /* 240: addi x15,x30,0 */
    0x0017F793,  /* 244: andi x15,x15,1 */
    0xDC0796E3,  /* 248: bne x15,x0,14 <idle> */
    0x7C002783,  /* 24C: lw x15,1984(x0) */
    0x08000393,  /* 250: addi x7,x0,128 */
    0xDC77F0E3,  /* 254: bgeu x15,x7,14 <idle> */
    0x00878793,  /* 258: addi x15,x15,8 */
    0x7CF02023,  /* 25C: sw x15,1984(x0) */
    0x00000A93,  /* 260: addi x21,x0,0 */
    0x000F8313,  /* 264: addi x6,x31,0 */
    0x00129793,  /* 268: slli x15,x5,0x1 */
    0x00F30333,  /* 26C: add x6,x6,x15 */
    0x00229793,  /* 270: slli x15,x5,0x2 */
    0x00F30333,  /* 274: add x6,x6,x15 */
    0xFB5FF0EF,  /* 278: jal x1,22c <until> */
    0x00020A93,  /* 27C: addi x21,x4,0 */
    0xD95FF06F,  /* 280: jal x0,14 <idle> */
};

#endif

static inline int bio_can_init(uint32_t tx_bio_pin, uint32_t rx_bio_pin,
                               uint32_t bitrate)
{
    uint32_t div = FCLK_HZ / (bitrate * 4u);

    bio_can_bitrate = bitrate;

    if (div == 0u || div > 65535u) {
        return -1;
    }

    bio_init(FCLK_HZ);
    bio_load_code_words(0, bio_can_tx_code,
                        sizeof(bio_can_tx_code) / 4u);
    bio_load_code_words(1, bio_can_rx_code,
                        sizeof(bio_can_rx_code) / 4u);
    bio_map_pin(tx_bio_pin);
    bio_map_pin(rx_bio_pin);
    bio_set_divider(0, (uint16_t)div, 0);
    bio_event_clear(1u);

    bio_start_cores(0x3);

    bio_push_fifo3(1u << rx_bio_pin);
    bio_push_fifo3(1u << tx_bio_pin);
    bio_push_fifo3(FCLK_HZ / bitrate);
    bio_push_fifo0(1u << tx_bio_pin);
    bio_push_fifo0(1u << rx_bio_pin);
    return 0;
}

/* One attempt: hands the frame to the transmit core and waits for it. */
static inline uint32_t bio_can_send_once(uint32_t id, const uint8_t *data,
                                         uint32_t dlc)
{
    uint32_t w[2] = { 0u, 0u };
    uint32_t i, spins;

    if (dlc > 8u) {
        dlc = 8u;
    }
    for (i = 0; i < dlc; i++) {
        w[i >> 2] |= (uint32_t)data[i] << (24u - 8u * (i & 3u));
    }

    bio_push_fifo0(w[0]);
    bio_push_fifo0(w[1]);
    bio_push_fifo0(((((id & 0x7FFu) << 7) | dlc) << 13) | dlc);

    for (spins = 0; bio_fifo_level(1) == 0u; spins++) {
        if (spins > 2000000u) {
            return BIO_CAN_TIMEOUT;
        }
    }
    return bio_pop_fifo1();
}

#ifdef BIO_CAN_CLASSIC

static inline uint32_t bio_can_send(uint32_t id, const uint8_t *data,
                                    uint32_t dlc)
{
    return bio_can_send_once(id, data, dlc);
}

#else

/* Sends a frame, again after a lost arbitration or an error. */
static inline uint32_t bio_can_send(uint32_t id, const uint8_t *data,
                                    uint32_t dlc)
{
    uint32_t tries = 0;
    uint32_t arb = 0;
    uint32_t status;

    if (bio_can_bus_off_until != 0u) {
        if (millis() < bio_can_bus_off_until) {
            return BIO_CAN_BUS_OFF;
        }
        bio_can_bus_off_until = 0;
        bio_can_tec = 0;
    }

    while (1) {
        status = bio_can_send_once(id, data, dlc);

        if (status == BIO_CAN_OK) {
            if (bio_can_tec > 0u) {
                bio_can_tec--;
            }
            return status;
        }
        if (status == BIO_CAN_TIMEOUT) {
            return status;
        }
        if (status == BIO_CAN_LOST && arb < BIO_CAN_ARB_RETRIES) {
            arb++;
            bio_can_arb_lost++;
            continue;
        }
        if (status == BIO_CAN_NO_ACK) {
            if (bio_can_tec < 128u) {
                bio_can_tec += 8u;
            }
        } else {
            bio_can_tec += 8u;
        }
        if (bio_can_tec >= 256u) {
            uint32_t ms = (128u * 11u * 1000u) / bio_can_bitrate + 1u;

            bio_can_bus_off_count++;
            bio_can_bus_off_until = millis() + ms;
            return BIO_CAN_BUS_OFF;
        }
        if (tries >= BIO_CAN_RETRIES) {
            return status;
        }
        tries++;
        bio_can_retries++;
    }
}

#endif

static inline int bio_can_receive(bio_can_frame_t *f)
{
    uint32_t h, w[2], i;

    if (bio_fifo_level(2) < 3u) {
        return 0;
    }
    h = bio_pop_fifo2();
    w[0] = bio_pop_fifo2();
    w[1] = bio_pop_fifo2();

    f->id = (h >> 7) & 0x7FFu;
    f->rtr = (h >> 6) & 1u;
    f->dlc = h & 15u;
    if (f->dlc > 8u) {
        f->dlc = 8u;
    }
    for (i = 0; i < 8u; i++) {
        f->data[i] = (uint8_t)(w[i >> 2] >> (24u - 8u * (i & 3u)));
    }
    return 1;
}

#define BIO_CAN_QUEUE       32u

static bio_can_frame_t bio_can_queue[BIO_CAN_QUEUE];
static volatile uint32_t bio_can_queue_in;
static volatile uint32_t bio_can_queue_out;
static volatile uint32_t bio_can_queue_lost;

/* Moves waiting frames from the FIFO to the queue. For a timer interrupt. */
static inline void bio_can_service(void)
{
    bio_can_frame_t f;

    while (bio_can_receive(&f)) {
        if (bio_can_queue_in - bio_can_queue_out >= BIO_CAN_QUEUE) {
            bio_can_queue_lost++;
            continue;
        }
        bio_can_queue[bio_can_queue_in % BIO_CAN_QUEUE] = f;
        bio_can_queue_in++;
    }
}

/* Takes the oldest frame from the queue. Returns 1 when there was one. */
static inline int bio_can_get(bio_can_frame_t *f)
{
    if (bio_can_queue_out == bio_can_queue_in) {
        return 0;
    }
    *f = bio_can_queue[bio_can_queue_out % BIO_CAN_QUEUE];
    bio_can_queue_out++;
    return 1;
}

#endif
