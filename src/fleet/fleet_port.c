/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * What mbedTLS needs from the Dabao, entropy, signing and a few C calls
 * Signing goes to the key vault, so the private key stays in machine mode.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include "bao.h"
#include "hardware/trng.h"
#include "bao_keyvault.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/entropy.h"
#include "mbedtls/error.h"

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    uint32_t w[8];

    (void)data;
    *olen = 0;
    while (len) {
        uint32_t n = len > sizeof(w) ? sizeof(w) : (uint32_t)len;
        if (trng_generate(w, (n + 3u) / 4u) != 0)
            return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
        for (uint32_t i = 0; i < n; i++)
            output[i] = (unsigned char)(w[i / 4u] >> (8u * (i % 4u)));
        output += n;
        *olen += n;
        len -= n;
    }
    for (uint32_t i = 0; i < 8u; i++)
        ((volatile uint32_t *)w)[i] = 0;
    return 0;
}

int mbedtls_ecdsa_sign(mbedtls_ecp_group *grp, mbedtls_mpi *r, mbedtls_mpi *s,
                       const mbedtls_mpi *d, const unsigned char *buf, size_t blen,
                       int (*f_rng)(void *, unsigned char *, size_t), void *p_rng)
{
    uint8_t hash[32];
    uint8_t sig[64];
    int ret;

    (void)d;
    (void)f_rng;
    (void)p_rng;
    if (grp->id != MBEDTLS_ECP_DP_SECP256R1 || blen > sizeof(hash))
        return MBEDTLS_ERR_ECP_BAD_INPUT_DATA;

    for (size_t i = 0; i < sizeof(hash); i++)
        hash[i] = 0;
    for (size_t i = 0; i < blen; i++)
        hash[sizeof(hash) - blen + i] = buf[i];

    if (keyvault_sign_hash(hash, sig) != KEYVAULT_OK)
        return MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;

    ret = mbedtls_mpi_read_binary(r, sig, 32);
    if (ret == 0)
        ret = mbedtls_mpi_read_binary(s, sig + 32, 32);
    return ret;
}

/* mbedTLS calls this only when its heap is found damaged. */
void fleet_exit(int code)
{
    mini_printf("\r\nmbedTLS stopped, code %d\r\n", code);
    for (;;) { }
}

void *memmove(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if (d < s) {
        while (n--)
            *d++ = *s++;
    } else if (d > s) {
        d += n;
        s += n;
        while (n--)
            *--d = *--s;
    }
    return dst;
}

size_t strlen(const char *s)
{
    size_t n = 0;

    while (s[n])
        n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
    while (n && *a && *a == *b) {
        a++;
        b++;
        n--;
    }
    return n ? (int)(uint8_t)*a - (int)(uint8_t)*b : 0;
}

/* Enough of vsnprintf for mbedTLS */
int fleet_vsnprintf(char *out, size_t size, const char *fmt, va_list ap)
{
    size_t n = 0;

#define PUT(ch) do { if (n + 1 < size) out[n] = (ch); n++; } while (0)

    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            PUT(*fmt);
            continue;
        }
        fmt++;
        char pad = ' ';
        int width = 0;
        if (*fmt == '0') {
            pad = '0';
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
        while (*fmt == 'l' || *fmt == 'z')
            fmt++;

        char tmp[12];
        int t = 0;
        unsigned int v;
        int neg = 0;

        switch (*fmt) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            while (s && *s)
                PUT(*s++);
            continue;
        }
        case 'c':
            PUT((char)va_arg(ap, int));
            continue;
        case 'd': {
            int x = va_arg(ap, int);
            neg = x < 0;
            v = neg ? (unsigned int)(-(x + 1)) + 1u : (unsigned int)x;
            do { tmp[t++] = (char)('0' + v % 10u); v /= 10u; } while (v);
            break;
        }
        case 'u':
            v = va_arg(ap, unsigned int);
            do { tmp[t++] = (char)('0' + v % 10u); v /= 10u; } while (v);
            break;
        case 'x':
        case 'X':
            v = va_arg(ap, unsigned int);
            do { tmp[t++] = "0123456789abcdef"[v & 15u]; v >>= 4; } while (v);
            break;
        case '%':
            PUT('%');
            continue;
        default:
            continue;
        }
        if (neg)
            width--;
        if (neg && pad == '0')
            PUT('-');
        for (int w = t; w < width; w++)
            PUT(pad);
        if (neg && pad != '0')
            PUT('-');
        while (t)
            PUT(tmp[--t]);
    }
    if (size)
        out[n < size ? n : size - 1] = 0;
    return (int)n;
#undef PUT
}

int fleet_snprintf(char *out, size_t size, const char *fmt, ...)
{
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = fleet_vsnprintf(out, size, fmt, ap);
    va_end(ap);
    return n;
}
