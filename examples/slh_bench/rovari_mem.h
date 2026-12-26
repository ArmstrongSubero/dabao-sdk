/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Word at a time memcpy and memset for the PQ libraries
 * Unaligned ends go a byte at a time, the core traps on misaligned words.
 * Turned on by ROVARI_PQ_FAST_MEM.
 */

#ifndef ROVARI_MEM_H
#define ROVARI_MEM_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t __attribute__((may_alias)) rovari_word_t;

__attribute__((optimize("no-tree-loop-distribute-patterns")))
static inline void *rovari_memset(void *dst, int val, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    uint32_t w = (uint8_t)val;

    w |= w << 8;
    w |= w << 16;

    while (n > 0 && ((uintptr_t)d & 3u) != 0) {
        *d++ = (uint8_t)val;
        n--;
    }

    while (n >= 16) {
        rovari_word_t *p = (rovari_word_t *)d;

        p[0] = w;
        p[1] = w;
        p[2] = w;
        p[3] = w;
        d += 16;
        n -= 16;
    }

    while (n >= 4) {
        *(rovari_word_t *)d = w;
        d += 4;
        n -= 4;
    }

    while (n > 0) {
        *d++ = (uint8_t)val;
        n--;
    }

    return dst;
}

__attribute__((optimize("no-tree-loop-distribute-patterns")))
static inline void *rovari_memcpy(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if ((((uintptr_t)d ^ (uintptr_t)s) & 3u) == 0) {
        while (n > 0 && ((uintptr_t)d & 3u) != 0) {
            *d++ = *s++;
            n--;
        }

        while (n >= 16) {
            rovari_word_t *pd = (rovari_word_t *)d;
            const rovari_word_t *ps = (const rovari_word_t *)s;
            uint32_t a = ps[0];
            uint32_t b = ps[1];
            uint32_t c = ps[2];
            uint32_t e = ps[3];

            pd[0] = a;
            pd[1] = b;
            pd[2] = c;
            pd[3] = e;
            d += 16;
            s += 16;
            n -= 16;
        }

        while (n >= 4) {
            *(rovari_word_t *)d = *(const rovari_word_t *)s;
            d += 4;
            s += 4;
            n -= 4;
        }
    }

    while (n > 0) {
        *d++ = *s++;
        n--;
    }

    return dst;
}

__attribute__((optimize("no-tree-loop-distribute-patterns")))
static inline void rovari_memxor(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if ((((uintptr_t)d ^ (uintptr_t)s) & 3u) == 0) {
        while (n > 0 && ((uintptr_t)d & 3u) != 0) {
            *d++ ^= *s++;
            n--;
        }

        while (n >= 4) {
            *(rovari_word_t *)d ^= *(const rovari_word_t *)s;
            d += 4;
            s += 4;
            n -= 4;
        }
    }

    while (n > 0) {
        *d++ ^= *s++;
        n--;
    }
}

#endif
