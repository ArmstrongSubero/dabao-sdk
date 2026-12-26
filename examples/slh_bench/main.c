/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * slh_bench, SLH-DSA-SHA2-128s and 128f on the Dabao
 *
 * Part 1 checks key generation and signing against NIST ACVP vectors.
 * Part 2 times each operation and prints cycles and stack use.
 *
 * Uses slhdsa-c, see THIRD_PARTY_NOTICES.txt.
 * Library calls run on a 32 KB stack in .bss.
 * Benchmark only, a product needs a DRBG and health tests on the TRNG.
 */

/* Speed ups, each on with 1 and off with 0. */
#define SLH_SHA256_ASM   1
#define SLH_SCE_SHA256   1
#define SLH_FAST_MEM     1
#define SLH_PARALLEL     1

/* Optimisation level for the library only, 0 keeps the build's own. */
#define SLH_LIB_OPT      3

/* Timed runs for each parameter set. */
#define SLH_RUNS_128F    20u
#define SLH_RUNS_128S    5u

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

#include "bao.h"
#include "hardware/sha.h"
#include "hardware/trng.h"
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

#define SLH_PK_MAX       32u
#define SLH_SK_MAX       64u
#define SLH_SIG_MAX      17088u
#define SLH_STACK_BYTES  (32u * 1024u)
#define SLH_STACK_FILL   0xA5C3A5C3u

static uint32_t s_slh_stack[SLH_STACK_BYTES / 4] __attribute__((aligned(16)));

static uint32_t s_pass;
static uint32_t s_total;

static uint8_t s_pk[SLH_PK_MAX];
static uint8_t s_sk[SLH_SK_MAX];
static uint8_t s_sig[SLH_SIG_MAX];
static size_t  s_sig_len;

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

/* Random bytes for key generation. */
static int slh_rbg(uint8_t *out, size_t outlen)
{
    uint32_t w[8];

    while (outlen > 0) {
        size_t n = outlen < sizeof(w) ? outlen : sizeof(w);

        if (trng_generate(w, 8) != 0)
            return -1;

        memcpy(out, w, n);
        out += n;
        outlen -= n;
    }

    memset(w, 0, sizeof(w));
    return 0;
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

typedef enum {
    OP_KEYGEN_SEED,
    OP_KEYGEN,
    OP_SIGN,
    OP_VERIFY,
} slh_op_t;

typedef struct {
    slh_op_t           op;
    const slh_param_t *prm;
    const uint8_t     *seed;
    const uint8_t     *prf;
    const uint8_t     *pkseed;
    const uint8_t     *sk;
    const uint8_t     *msg;
    uint32_t           msg_len;
    const uint8_t     *ctx;
    uint32_t           ctx_len;
    const uint8_t     *addrnd;
    int                rc;
    uint64_t           cycles;
} slh_job_t;

static void slh_job(void *p)
{
    slh_job_t *j = (slh_job_t *)p;
    uint64_t t0;
    uint64_t t1;
    int rc = -1;

    t0 = cycles_now();

    switch (j->op) {
    case OP_KEYGEN_SEED:
        rc = slh_keygen_internal(s_sk, s_pk, j->seed, j->prf, j->pkseed, j->prm);
        break;
    case OP_KEYGEN:
        rc = slh_keygen(s_sk, s_pk, slh_rbg, j->prm);
        break;
    case OP_SIGN:
        s_sig_len = slh_sign(s_sig, j->msg, j->msg_len, j->ctx, j->ctx_len,
                             j->sk, j->addrnd, j->prm);
        rc = s_sig_len == slh_sig_sz(j->prm) ? 0 : -1;
        break;
    case OP_VERIFY:
        rc = slh_verify(j->msg, j->msg_len, s_sig, s_sig_len, j->ctx,
                        j->ctx_len, s_pk, j->prm) == 1 ? 0 : -1;
        break;
    }

    t1 = cycles_now();

    j->rc = rc;
    j->cycles = t1 - t0;
}

/* Runs one job on the private stack, returns its result code. */
static int slh_run(slh_job_t *j, uint64_t *cycles, uint32_t *stack_used)
{
    uint32_t i;
    uint32_t words = SLH_STACK_BYTES / 4;

    for (i = 0; i < words; i++)
        s_slh_stack[i] = SLH_STACK_FILL;

    j->rc = -1;
    j->cycles = 0;

    slh_call_on_stack(j, slh_job, &s_slh_stack[words]);

    for (i = 0; i < words && s_slh_stack[i] == SLH_STACK_FILL; i++) {
    }

    if (cycles)
        *cycles = j->cycles;
    if (stack_used)
        *stack_used = (words - i) * 4;

    return j->rc;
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

static bool same(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    uint8_t d = 0;

    for (uint32_t i = 0; i < n; i++)
        d |= a[i] ^ b[i];

    return d == 0;
}

static bool sha256_is(const uint8_t *data, uint32_t len, const uint8_t want[32])
{
    sha256_ctx_t ctx;
    uint8_t got[32];

    if (sha256_stream_init(&ctx) != SHA_OK)
        return false;
    if (sha256_stream_update(&ctx, data, len) != SHA_OK)
        return false;
    if (sha256_stream_final(&ctx, got) != SHA_OK)
        return false;

    return same(got, want, 32);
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

typedef struct {
    const char        *name;
    const slh_param_t *prm;
    const uint8_t     *sk_seed;
    const uint8_t     *sk_prf;
    const uint8_t     *pk_seed;
    const uint8_t     *pk;
    const uint8_t     *sk;
    const uint8_t     *det_sk;
    const uint8_t     *det_msg;
    uint32_t           det_msg_len;
    const uint8_t     *det_ctx;
    uint32_t           det_ctx_len;
    const uint8_t     *det_sig_sha;
    const uint8_t     *hedge_sk;
    const uint8_t     *hedge_msg;
    uint32_t           hedge_msg_len;
    const uint8_t     *hedge_ctx;
    uint32_t           hedge_ctx_len;
    const uint8_t     *hedge_addrnd;
    const uint8_t     *hedge_sig_sha;
    uint32_t           runs;
} slh_set_t;

static const slh_set_t s_sets[2] = {
    {
        "SLH-DSA-SHA2-128f", &slh_dsa_sha2_128f,
        KAT_S128F_SK_SEED, KAT_S128F_SK_PRF, KAT_S128F_PK_SEED,
        KAT_S128F_PK, KAT_S128F_SK,
        KAT_S128F_DET_SK, KAT_S128F_DET_MSG, KAT_S128F_DET_MSG_LEN,
        KAT_S128F_DET_CTX, KAT_S128F_DET_CTX_LEN, KAT_S128F_DET_SIG_SHA256,
        KAT_S128F_HEDGE_SK, KAT_S128F_HEDGE_MSG, KAT_S128F_HEDGE_MSG_LEN,
        KAT_S128F_HEDGE_CTX, KAT_S128F_HEDGE_CTX_LEN, KAT_S128F_HEDGE_ADDRND,
        KAT_S128F_HEDGE_SIG_SHA256,
        SLH_RUNS_128F,
    },
    {
        "SLH-DSA-SHA2-128s", &slh_dsa_sha2_128s,
        KAT_S128S_SK_SEED, KAT_S128S_SK_PRF, KAT_S128S_PK_SEED,
        KAT_S128S_PK, KAT_S128S_SK,
        KAT_S128S_DET_SK, KAT_S128S_DET_MSG, KAT_S128S_DET_MSG_LEN,
        KAT_S128S_DET_CTX, KAT_S128S_DET_CTX_LEN, KAT_S128S_DET_SIG_SHA256,
        KAT_S128S_HEDGE_SK, KAT_S128S_HEDGE_MSG, KAT_S128S_HEDGE_MSG_LEN,
        KAT_S128S_HEDGE_CTX, KAT_S128S_HEDGE_CTX_LEN, KAT_S128S_HEDGE_ADDRND,
        KAT_S128S_HEDGE_SIG_SHA256,
        SLH_RUNS_128S,
    },
};

static void known_answers(const slh_set_t *s)
{
    slh_job_t j;
    uint64_t c;
    int rc;
    int a;
    int b;

    memset(&j, 0, sizeof(j));
    j.prm = s->prm;

    mini_printf("\r\nPart 1, %s known answers from NIST ACVP\r\n", s->name);

    j.op = OP_KEYGEN_SEED;
    j.seed = s->sk_seed;
    j.prf = s->sk_prf;
    j.pkseed = s->pk_seed;
    rc = slh_run(&j, &c, NULL);
    mini_printf("%s key pair from seeds, public key", s->name);
    result(rc == 0 && same(s_pk, s->pk, 2 * s->prm->n));
    mini_printf("%s key pair from seeds, secret key", s->name);
    result(same(s_sk, s->sk, 4 * s->prm->n));
    mini_printf("  took ");
    print_time(c);
    mini_printf("\r\n");

    j.op = OP_SIGN;
    j.sk = s->det_sk;
    j.msg = s->det_msg;
    j.msg_len = s->det_msg_len;
    j.ctx = s->det_ctx;
    j.ctx_len = s->det_ctx_len;
    j.addrnd = NULL;
    rc = slh_run(&j, &c, NULL);
    mini_printf("%s deterministic signature", s->name);
    result(rc == 0 && sha256_is(s_sig, s_sig_len, s->det_sig_sha));
    mini_printf("  took ");
    print_time(c);
    mini_printf("\r\n");

    memcpy(s_pk, s->det_sk + 2 * s->prm->n, 2 * s->prm->n);
    j.op = OP_VERIFY;
    rc = slh_run(&j, &c, NULL);
    mini_printf("%s verify deterministic signature", s->name);
    result(rc == 0);

    j.op = OP_SIGN;
    j.sk = s->hedge_sk;
    j.msg = s->hedge_msg;
    j.msg_len = s->hedge_msg_len;
    j.ctx = s->hedge_ctx;
    j.ctx_len = s->hedge_ctx_len;
    j.addrnd = s->hedge_addrnd;
    rc = slh_run(&j, &c, NULL);
    mini_printf("%s hedged signature", s->name);
    result(rc == 0 && sha256_is(s_sig, s_sig_len, s->hedge_sig_sha));

    memcpy(s_pk, s->hedge_sk + 2 * s->prm->n, 2 * s->prm->n);
    j.op = OP_VERIFY;
    rc = slh_run(&j, &c, NULL);
    mini_printf("%s verify hedged signature", s->name);
    result(rc == 0);

    {
        uint8_t m[256];

        memcpy(m, s->hedge_msg, s->hedge_msg_len);
        m[0] ^= 1u;
        j.msg = m;
        a = slh_run(&j, &c, NULL);
        j.msg = s->hedge_msg;
    }

    s_sig[100] ^= 1u;
    b = slh_run(&j, &c, NULL);
    s_sig[100] ^= 1u;

    mini_printf("%s rejects a changed message and a changed signature", s->name);
    result(a != 0 && b != 0);
}

typedef struct {
    const char *name;
    const char *op;
    uint32_t    runs;
    uint64_t    min;
    uint64_t    max;
    uint64_t    sum;
    uint32_t    stack;
    uint32_t    bad;
} slh_stat_t;

static void stat_start(slh_stat_t *s, const char *name, const char *op,
                       uint32_t runs)
{
    s->name = name;
    s->op = op;
    s->runs = runs;
    s->min = UINT64_MAX;
    s->max = 0;
    s->sum = 0;
    s->stack = 0;
    s->bad = 0;
}

static void stat_add(slh_stat_t *s, uint32_t run, uint64_t cycles,
                     uint32_t stack, bool ok)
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

    mini_printf("  %s %s run %u of %u, ", s->name, s->op, run, s->runs);
    print_u64(cycles);
    mini_printf(" cycles, ");
    print_time(cycles);
    mini_printf("%s\r\n", ok ? "" : ", FAILED");
}

static void stat_print(const slh_stat_t *s)
{
    uint64_t mean = s->sum / s->runs;

    mini_printf("%s %s\r\n", s->name, s->op);
    mini_printf("  cycles least ");
    print_u64(s->min);
    mini_printf(", mean ");
    print_u64(mean);
    mini_printf(", most ");
    print_u64(s->max);
    mini_printf("\r\n");
    mini_printf("  mean time ");
    print_time(mean);
    mini_printf(", stack %u bytes, failed runs %u\r\n", s->stack, s->bad);
}

static slh_stat_t s_stats[2][3];

static void benchmark(uint32_t which)
{
    static const uint8_t msg[] = "Rovari PQ benchmark message";
    const slh_set_t *s = &s_sets[which];
    slh_stat_t *kg = &s_stats[which][0];
    slh_stat_t *sg = &s_stats[which][1];
    slh_stat_t *vf = &s_stats[which][2];
    slh_job_t j;
    uint64_t c;
    uint32_t st;
    int rc;

    mini_printf("\r\nPart 2, %s timing, %u runs, TRNG randomness\r\n",
                s->name, s->runs);

    stat_start(kg, s->name, "key pair", s->runs);
    stat_start(sg, s->name, "sign", s->runs);
    stat_start(vf, s->name, "verify", s->runs);

    memset(&j, 0, sizeof(j));
    j.prm = s->prm;
    j.msg = msg;
    j.msg_len = sizeof(msg) - 1;
    j.ctx = NULL;
    j.ctx_len = 0;

    for (uint32_t r = 1; r <= s->runs; r++) {
        uint8_t addrnd[16];

        j.op = OP_KEYGEN;
        rc = slh_run(&j, &c, &st);
        stat_add(kg, r, c, st, rc == 0);

        if (slh_rbg(addrnd, s->prm->n) != 0)
            rc = -1;

        j.op = OP_SIGN;
        j.sk = s_sk;
        j.addrnd = addrnd;
        rc = slh_run(&j, &c, &st);
        stat_add(sg, r, c, st, rc == 0);

        j.op = OP_VERIFY;
        rc = slh_run(&j, &c, &st);
        stat_add(vf, r, c, st, rc == 0);
    }
}

int main(void)
{
    bao_init();
    trng_init();
    sha256_init();

    mini_printf("\r\nslh_bench, SLH-DSA-SHA2-128f and SLH-DSA-SHA2-128s\r\n");
    mini_printf("SHA-256 on the CPU in %s, on the SCE %s\r\n",
                SLH_SHA256_ASM ? "RV32 assembly" : "portable C",
                SLH_SCE_SHA256 ? "on" : "off");
    mini_printf("WOTS+ key generation %s\r\n",
                SLH_PARALLEL ? "on the CPU and the SCE together" : "as the library does it");
    mini_printf("memcpy and memset %s\r\n", SLH_FAST_MEM ? "word at a time" : "SDK");
    mini_printf("library at %s\r\n",
                SLH_LIB_OPT == 3 ? "-O3" : SLH_LIB_OPT == 2 ? "-O2" : "the build's level");
    mini_printf("cycle counter %u per microsecond\r\n", cycles_per_us());

    known_answers(&s_sets[0]);
    known_answers(&s_sets[1]);
    benchmark(0);
    benchmark(1);

    mini_printf("\r\nSummary, CPU at %u cycles per microsecond\r\n", cycles_per_us());
    for (uint32_t w = 0; w < 2; w++)
        for (uint32_t k = 0; k < 3; k++)
            stat_print(&s_stats[w][k]);

    {
        uint32_t bad = 0;

        for (uint32_t w = 0; w < 2; w++)
            for (uint32_t k = 0; k < 3; k++)
                bad += s_stats[w][k].bad;

        mini_printf("All timed runs correct");
        result(bad == 0);
    }

    mini_printf("\r\nslh_bench done, %u of %u PASS\r\n", s_pass, s_total);

    while (1) {
        delay_ms(1000);
    }

    return 0;
}
