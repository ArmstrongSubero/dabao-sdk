/*
 * biocore.h: what a C program running on a BIO core can reach
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * For programs built with bioc.py. Registers x16 to x31 of a BIO core
 * are its FIFOs, pins, events and clock, and these calls are the only
 * way a C program touches them.
 */

#ifndef BIOCORE_H
#define BIOCORE_H

#include <stdint.h>

#define BIO_INLINE static inline __attribute__((always_inline))

#define BIO_GET(reg) \
    ({ uint32_t bio_v; __asm__ volatile ("mv %0, " reg : "=r"(bio_v)); bio_v; })

#define BIO_PUT(reg, value) \
    __asm__ volatile ("mv " reg ", %0" : : "r"((uint32_t)(value)))

/* FIFOs 0 to 3. A read waits for a word, a write waits for room. */

BIO_INLINE uint32_t fifo_read(int fifo)
{
    switch (fifo) {
    case 0:  return BIO_GET("x16");
    case 1:  return BIO_GET("x17");
    case 2:  return BIO_GET("x18");
    default: return BIO_GET("x19");
    }
}

BIO_INLINE void fifo_write(int fifo, uint32_t value)
{
    switch (fifo) {
    case 0:  BIO_PUT("x16", value); break;
    case 1:  BIO_PUT("x17", value); break;
    case 2:  BIO_PUT("x18", value); break;
    default: BIO_PUT("x19", value); break;
    }
}

/* Stops the core until its next quantum. */

BIO_INLINE void wait_quantum(void)
{
    __asm__ volatile ("mv x20, zero");
}

/* Pins. Writes only reach the pins named in the mask. */

BIO_INLINE uint32_t pins_read(void)            { return BIO_GET("x21"); }
BIO_INLINE void pins_write(uint32_t levels)    { BIO_PUT("x21", levels); }
BIO_INLINE void pins_high(uint32_t pins)       { BIO_PUT("x22", pins); }
BIO_INLINE void pins_low(uint32_t pins)        { BIO_PUT("x23", ~pins); }
BIO_INLINE void pins_output(uint32_t pins)     { BIO_PUT("x24", pins); }
BIO_INLINE void pins_input(uint32_t pins)      { BIO_PUT("x25", pins); }
BIO_INLINE void pins_mask(uint32_t mask)       { BIO_PUT("x26", mask); }

/* Events, 24 bits shared by the four cores and the host. */

BIO_INLINE void event_mask(uint32_t mask)      { BIO_PUT("x27", mask); }
BIO_INLINE void event_set(uint32_t bits)       { BIO_PUT("x28", bits); }
BIO_INLINE void event_clear(uint32_t bits)     { BIO_PUT("x29", bits); }

/* With a mask set this waits for one of the masked events. */

BIO_INLINE uint32_t event_read(void)           { return BIO_GET("x30"); }

/* Clocks since the core started, 30 bits. */

BIO_INLINE uint32_t clock_count(void)
{
    return (BIO_GET("x31") << 2) >> 2;
}

BIO_INLINE uint32_t core_id(void)
{
    return BIO_GET("x31") >> 30;
}

/* Waits until the clock count reaches a target up to 2^29 clocks ahead. */

BIO_INLINE void wait_clock(uint32_t target)
{
    while ((int32_t)((BIO_GET("x31") - target) << 2) < 0) {
    }
}

#endif
