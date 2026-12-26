/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * slh_verify, SLH-DSA-SHA2-128f and 128s verification on the Dabao
 *
 * Part 1 checks NIST ACVP cases, good and bad.
 * Part 2 times each good signature SLH_RUNS times.
 *
 * Uses slhdsa-c, see THIRD_PARTY_NOTICES.txt.
 * Library calls run on a 32 KB stack in .bss.
 */

/* Speed ups, each on with 1 and off with 0. */
#define SLH_SHA256_ASM   1
#define SLH_SCE_SHA256   1
#define SLH_FAST_MEM     1
#define SLH_PARALLEL     1
#define SLH_BIO          1

/* Optimisation level for the library only, 0 keeps the build's own. */
#define SLH_LIB_OPT      3

/* Timed runs for each valid signature. */
#define SLH_RUNS         25u

#if SLH_SHA256_ASM
#define ROVARI_SLH_SHA256_ASM
#endif
#if SLH_SCE_SHA256
#define ROVARI_SLH_SCE_SHA256
#endif
#if SLH_FAST_MEM
#define ROVARI_SLH_FAST_MEM
#endif
#if SLH_PARALLEL
#define ROVARI_SLH_PARALLEL
#endif
#if SLH_BIO
#if !SLH_PARALLEL
#error "SLH_BIO needs SLH_PARALLEL"
#endif
#define ROVARI_SLH_BIO
#endif

#include "bao.h"
#include <string.h>

#if SLH_FAST_MEM
#include "rovari_mem.h"
#endif

#if SLH_LIB_OPT == 2
#pragma GCC push_options
#pragma GCC optimize("O2")
#elif SLH_LIB_OPT == 3
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#include "slhdsa/sha2_256.c"
#include "slhdsa/sha2_512.c"
#include "slhdsa/slh_sha2.c"
#include "slhdsa/slh_dsa.c"

#if SLH_LIB_OPT == 2 || SLH_LIB_OPT == 3
#pragma GCC pop_options
#endif

#include "slh_vectors.h"

#define SLH_STACK_BYTES  (32u * 1024u)
#define SLH_STACK_FILL   0xA5C3A5C3u

static uint32_t s_slh_stack[SLH_STACK_BYTES / 4] __attribute__((aligned(16)));

static uint32_t s_pass;
static uint32_t s_total;

static const slh_param_t *const s_prm[2] = {
    &slh_dsa_sha2_128f,
    &slh_dsa_sha2_128s,
};

#if SLH_FAST_MEM
/* The compiler emits memcpy and memset too, so replace them everywhere */
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *dst, const void *src, size_t n)
{
    return rovari_memcpy(dst, src, n);
}

__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *memset(void *dst, int val, size_t n)
{
    return rovari_memset(dst, val, n);
}
#endif

/* The library needs memmove once and the SDK has none. */
__attribute__((weak, optimize("no-tree-loop-distribute-patterns")))
void *memmove(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if (d == s || n == 0)
        return dst;

    if (d < s) {
        while (n--)
            *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n--)
            *--d = *--s;
    }

    return dst;
}

static uint64_t cycles_now(void)
{
    uint32_t hi_a;
    uint32_t lo;
    uint32_t hi_b;

    do {
        __asm__ volatile ("csrr %0, " BAO_CSR_CYCLEH : "=r"(hi_a));
        __asm__ volatile ("csrr %0, " BAO_CSR_CYCLE  : "=r"(lo));
        __asm__ volatile ("csrr %0, " BAO_CSR_CYCLEH : "=r"(hi_b));
    } while (hi_a != hi_b);

    return ((uint64_t)hi_b << 32) | lo;
}

/* Call fn(arg) on another stack, then switch back */
__attribute__((naked, noinline))
static void slh_call_on_stack(__attribute__((unused)) void *arg,
                              __attribute__((unused)) void (*fn)(void *),
                              __attribute__((unused)) void *top)
{
    __asm__ volatile (
        "addi a2, a2, -16\n"
        "sw   ra, 12(a2)\n"
        "sw   sp, 8(a2)\n"
        "mv   sp, a2\n"
        "jalr a1\n"
        "lw   ra, 12(sp)\n"
        "lw   sp, 8(sp)\n"
        "ret\n"
    );
}

typedef struct {
    const slh_case_t *c;
    int               ok;
    uint64_t          cycles;
} slh_job_t;

static void slh_job(void *p)
{
    slh_job_t *j = (slh_job_t *)p;
    const slh_case_t *c = j->c;
    const slh_param_t *prm = s_prm[c->set];
    uint64_t t0;
    uint64_t t1;

    t0 = cycles_now();

    if (c->internal) {
        j->ok = slh_verify_internal(c->msg, c->msg_len, c->sig, c->sig_len,
                                    c->pk, prm);
    } else {
        j->ok = slh_verify(c->msg, c->msg_len, c->sig, c->sig_len,
                           c->ctx, c->ctx_len, c->pk, prm);
    }

    t1 = cycles_now();
    j->cycles = t1 - t0;
}

/* Verifies one case on the private stack, returns 1 if it verified. */
static int slh_run(const slh_case_t *c, uint64_t *cycles, uint32_t *stack_used)
{
    slh_job_t j;
    uint32_t i;
    uint32_t words = SLH_STACK_BYTES / 4;

    for (i = 0; i < words; i++)
        s_slh_stack[i] = SLH_STACK_FILL;

    j.c = c;
    j.ok = 0;
    j.cycles = 0;

    slh_call_on_stack(&j, slh_job, &s_slh_stack[words]);

    for (i = 0; i < words && s_slh_stack[i] == SLH_STACK_FILL; i++) {
    }

    if (cycles)
        *cycles = j.cycles;
    if (stack_used)
        *stack_used = (words - i) * 4;

    return j.ok;
}

static void result(bool ok)
{
    s_total++;

    if (ok) {
        s_pass++;
        mini_printf(" PASS\r\n");
    } else {
        mini_printf(" FAIL\r\n");
    }
}

/* mini_printf has no 64 bit conversion, so long numbers go out in parts. */
static void print_u64(uint64_t v)
{
    char buf[21];
    int i = 20;

    buf[i] = 0;
    do {
        buf[--i] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0 && i > 0);

    mini_printf("%s", &buf[i]);
}

static void print_time(uint64_t cycles)
{
    uint64_t us = cycles / cycles_per_us();

    print_u64(us / 1000u);
    mini_printf(".%03u ms", (uint32_t)(us % 1000u));
}

static void nist_cases(void)
{
    mini_printf("\r\nPart 1, NIST ACVP verification cases\r\n");

    for (uint32_t i = 0; i < SLH_CASES; i++) {
        const slh_case_t *c = &s_cases[i];
        uint64_t cyc;
        int ok = slh_run(c, &cyc, NULL);

        mini_printf("%s tc %u, %s, ", s_prm[c->set]->alg_id, (uint32_t)c->tc,
                    c->valid ? "valid, verified" : "forged, rejected");
        print_time(cyc);
        result(ok == c->valid);
    }
}

typedef struct {
    uint64_t min;
    uint64_t max;
    uint64_t sum;
    uint32_t runs;
    uint32_t stack;
    uint32_t bad;
} slh_stat_t;

static void stat_start(slh_stat_t *s)
{
    s->min = UINT64_MAX;
    s->max = 0;
    s->sum = 0;
    s->runs = 0;
    s->stack = 0;
    s->bad = 0;
}

static void stat_add(slh_stat_t *s, uint64_t cycles, uint32_t stack, bool ok)
{
    if (cycles < s->min)
        s->min = cycles;
    if (cycles > s->max)
        s->max = cycles;
    if (stack > s->stack)
        s->stack = stack;
    if (!ok)
        s->bad++;

    s->sum += cycles;
    s->runs++;
}

static void stat_print(const slh_stat_t *s)
{
    uint64_t mean = s->sum / s->runs;
    uint64_t per_s = ((uint64_t)cycles_per_us() * 1000000u * 10u) / mean;

    mini_printf("  cycles least ");
    print_u64(s->min);
    mini_printf(", mean ");
    print_u64(mean);
    mini_printf(", most ");
    print_u64(s->max);
    mini_printf("\r\n  mean time ");
    print_time(mean);
    mini_printf(", ");
    print_u64(per_s / 10u);
    mini_printf(".%u verifications per second\r\n", (uint32_t)(per_s % 10u));
    mini_printf("  stack %u bytes, failed runs %u\r\n", s->stack, s->bad);
}

static slh_stat_t s_sets[2];

static void benchmark(void)
{
    mini_printf("\r\nPart 2, timing, each valid signature %u times\r\n", SLH_RUNS);

    stat_start(&s_sets[0]);
    stat_start(&s_sets[1]);

    for (uint32_t i = 0; i < SLH_CASES; i++) {
        const slh_case_t *c = &s_cases[i];
        slh_stat_t one;

        if (!c->valid)
            continue;

        stat_start(&one);

        for (uint32_t r = 1; r <= SLH_RUNS; r++) {
            uint64_t cyc;
            uint32_t st;
            int ok = slh_run(c, &cyc, &st);

            stat_add(&one, cyc, st, ok == 1);
            stat_add(&s_sets[c->set], cyc, st, ok == 1);

            mini_printf("  %s tc %u run %u of %u, ", s_prm[c->set]->alg_id,
                        (uint32_t)c->tc, r, SLH_RUNS);
            print_u64(cyc);
            mini_printf(" cycles, ");
            print_time(cyc);
            mini_printf("%s\r\n", ok == 1 ? "" : ", FAILED");
        }

        mini_printf("%s tc %u\r\n", s_prm[c->set]->alg_id, (uint32_t)c->tc);
        stat_print(&one);
    }
}

int main(void)
{
    bao_init();

    mini_printf("\r\nslh_verify, SLH-DSA-SHA2-128f and SLH-DSA-SHA2-128s\r\n");
    mini_printf("SHA-256 on the CPU in %s, on the SCE %s\r\n",
                SLH_SHA256_ASM ? "RV32 assembly" : "portable C",
                SLH_SCE_SHA256 ? "on" : "off");
    mini_printf("WOTS+ chains %s\r\n",
                SLH_PARALLEL ? "on the CPU and the SCE together" : "as the library does them");
    mini_printf("memcpy and memset %s\r\n", SLH_FAST_MEM ? "word at a time" : "SDK");
    mini_printf("library at %s\r\n",
                SLH_LIB_OPT == 3 ? "-O3" : SLH_LIB_OPT == 2 ? "-O2" : "the build's level");
    mini_printf("cycle counter %u per microsecond\r\n", cycles_per_us());
#if SLH_BIO
    mini_printf("BIO cores %s\r\n",
                rovari_bio_setup() == 0 ? "on, four chain lanes at 700 MHz" : "failed to start, not used");
#else
    mini_printf("BIO cores off\r\n");
#endif

    nist_cases();
    benchmark();

    mini_printf("\r\nSummary, CPU at %u cycles per microsecond\r\n", cycles_per_us());
    for (uint32_t k = 0; k < 2; k++) {
        mini_printf("%s verify, %u runs\r\n", s_prm[k]->alg_id, s_sets[k].runs);
        stat_print(&s_sets[k]);
    }

    mini_printf("All timed runs verified");
    result(s_sets[0].bad + s_sets[1].bad == 0);

    mini_printf("\r\nslh_verify done, %u of %u PASS\r\n", s_pass, s_total);

    while (1) {
        delay_ms(1000);
    }

    return 0;
}
