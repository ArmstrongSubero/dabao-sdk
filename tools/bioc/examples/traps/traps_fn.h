/*
 * traps_fn.h: arithmetic full of the constants a BIO core misreads
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Built twice, once for a BIO core and once for the main CPU, so the two
 * answers can be compared.
 */

#ifndef TRAPS_FN_H
#define TRAPS_FN_H

#include <stdint.h>

struct traps_rec {
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
    uint32_t e;
    uint32_t f;
    uint32_t g;
};

static uint32_t traps_table[8] = {
    0x00080000u, 0x000A0000u, 0x01400000u, 0x000F0000u,
    20u, 52u, 84u, 0xFFFFFFF4u,
};

static uint32_t traps_count;

__attribute__((noinline)) static uint32_t traps_step(uint32_t s, uint32_t k)
{
    s += 20u;
    s ^= 52u;
    s = (s << 20) | (s >> 12);
    s |= 20u;
    s &= ~84u;
    s += 0x00080000u;
    s ^= 0x000A0000u;
    s += 0x01400000u;
    s ^= 0x000F0000u;
    s += 0x00054321u;
    s = s * 20u + 84u;

    return s + k;
}

__attribute__((noinline)) static uint32_t traps_divide(uint32_t s)
{
    int32_t t = (int32_t)s;

    s ^= s / 7u;
    s += s % 20u;
    s += (uint32_t)(t / 20);
    s ^= (uint32_t)(t >> 20);

    if (t < 20) {
        s += 20u;
    }

    if (s < 0x00080000u) {
        s ^= 0x00140000u;
    }

    return s;
}

__attribute__((noinline)) static uint32_t traps_memory(uint32_t s)
{
    struct traps_rec r;
    volatile uint32_t pad[5];
    uint32_t i;

    r.a = s;
    r.f = s ^ 20u;
    r.g = s + 52u;

    for (i = 0; i < 5u; i++) {
        pad[i] = s + i * 20u;
    }

    s += r.f;
    s ^= r.g;
    s += pad[4] + pad[0];
    s += traps_table[s & 7u];
    s ^= traps_table[5];
    traps_table[5] += 20u;
    traps_count += 20u;

    return s + traps_count + r.a;
}

static uint32_t traps_mix(uint32_t seed)
{
    uint32_t s = seed;
    uint32_t i;

    for (i = 0; i < 20u; i++) {
        s = traps_step(s, i);
        s = traps_divide(s);
        s = traps_memory(s);
    }

    return s;
}

#endif
