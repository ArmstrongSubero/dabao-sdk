/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * pq_bench, ML-KEM and ML-DSA on the Dabao
 *
 * Part 1 checks known answers for the six parameter sets.
 * Part 2 times each operation and prints cycles and stack use.
 *
 * Uses mlkem-native and mldsa-native, see THIRD_PARTY_NOTICES.txt.
 * Library calls run on a 192 KB stack in .bss.
 * Benchmark only, a product needs a DRBG and health tests on the TRNG.
 */

/* Speed ups, each on with 1 and off with 0. */
#define PQ_KECCAK_ASM    1
#define PQ_SCE_KECCAK    1
#define PQ_NTT_ASM       1
#define PQ_KEM_NTT_ASM   1
#define PQ_FAST_MEM      1
#define PQ_BIO           1

/* Optimisation level for the two libraries only, 0 keeps the build's own. */
#define PQ_LIB_OPT       3

#if PQ_KECCAK_ASM
#define ROVARI_PQ_KECCAK_ASM
#endif
#if PQ_SCE_KECCAK
#define ROVARI_PQ_SCE_KECCAK
#endif
#if PQ_NTT_ASM
#define ROVARI_PQ_NTT_ASM
#endif
#if PQ_KEM_NTT_ASM
#define ROVARI_PQ_KEM_NTT_ASM
#endif
#if PQ_FAST_MEM
#define ROVARI_PQ_FAST_MEM
#endif
#if PQ_BIO
#define ROVARI_PQ_BIO
#endif

/* All three parameter sets of each algorithm go into this program. */
#define ROVARI_PQ_ALL_SETS

#include "bao.h"
#include "hardware/sha.h"
#include "hardware/trng.h"
#include <string.h>

#if PQ_LIB_OPT == 2
#pragma GCC push_options
#pragma GCC optimize("O2")
#elif PQ_LIB_OPT == 3
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#include "mlkem/mlkem_all.c"
#include "mldsa/mldsa_all.c"

#if PQ_LIB_OPT == 2 || PQ_LIB_OPT == 3
#pragma GCC pop_options
#endif
#include "mlkem/mlkem_all.h"
#include "mldsa/mldsa_all.h"

#if PQ_NTT_ASM
#include "rovari_ntt/mldsa_rv32im_asm.inc"
#endif

#include "pq_vectors.h"

#define PQ_RUNS          20u
#define PQ_STACK_BYTES   (192u * 1024u)
#define PQ_STACK_FILL    0xA5C3A5C3u

static uint32_t s_pq_stack[PQ_STACK_BYTES / 4] __attribute__((aligned(16)));

static uint32_t s_pass;
static uint32_t s_total;

/* One parameter set of ML-KEM, its sizes, calls and known answers. */
typedef struct {
    const char    *name;
    uint32_t       pk_len;
    uint32_t       sk_len;
    uint32_t       ct_len;
    int          (*keypair_derand)(uint8_t *pk, uint8_t *sk, const uint8_t *coins);
    int          (*enc_derand)(uint8_t *ct, uint8_t *ss, const uint8_t *pk,
                               const uint8_t *coins);
    int          (*keypair)(uint8_t *pk, uint8_t *sk);
    int          (*enc)(uint8_t *ct, uint8_t *ss, const uint8_t *pk);
    int          (*dec)(uint8_t *ss, const uint8_t *ct, const uint8_t *sk);
    const uint8_t *pk_sha;
    const uint8_t *sk_sha;
    const uint8_t *ct_sha;
    const uint8_t *ss;
    const uint8_t *ss_reject;
} pq_kem_t;

/* One parameter set of ML-DSA. */
typedef struct {
    const char    *name;
    uint32_t       pk_len;
    uint32_t       sk_len;
    uint32_t       sig_len;
    int          (*keypair_internal)(uint8_t *pk, uint8_t *sk, const uint8_t *seed);
    int          (*signature_internal)(uint8_t *sig, const uint8_t *m, size_t mlen,
                                       const uint8_t *pre, size_t prelen,
                                       const uint8_t *rnd, const uint8_t *sk,
                                       int externalmu);
    int          (*keypair)(uint8_t *pk, uint8_t *sk);
    int          (*signature)(uint8_t *sig, const uint8_t *m, size_t mlen,
                              const uint8_t *ctx, size_t ctxlen, const uint8_t *sk);
    int          (*verify)(const uint8_t *sig, const uint8_t *m, size_t mlen,
                           const uint8_t *ctx, size_t ctxlen, const uint8_t *pk);
    const uint8_t *pk_sha;
    const uint8_t *sk_sha;
    const uint8_t *sig_sha;
} pq_dsa_t;

#define PQ_KEM_SET(N)                                                       \
    { "ML-KEM-" #N, MLKEM##N##_PUBLICKEYBYTES, MLKEM##N##_SECRETKEYBYTES,   \
      MLKEM##N##_CIPHERTEXTBYTES,                                           \
      rovari_mlkem##N##_keypair_derand, rovari_mlkem##N##_enc_derand,       \
      rovari_mlkem##N##_keypair, rovari_mlkem##N##_enc, rovari_mlkem##N##_dec, \
      KAT_KEM##N##_PK_SHA256, KAT_KEM##N##_SK_SHA256, KAT_KEM##N##_CT_SHA256, \
      KAT_KEM##N##_SS, KAT_KEM##N##_SS_REJECT }

#define PQ_DSA_SET(N)                                                       \
    { "ML-DSA-" #N, MLDSA##N##_PUBLICKEYBYTES, MLDSA##N##_SECRETKEYBYTES,   \
      MLDSA##N##_BYTES,                                                     \
      rovari_mldsa##N##_keypair_internal, rovari_mldsa##N##_signature_internal, \
      rovari_mldsa##N##_keypair, rovari_mldsa##N##_signature,               \
      rovari_mldsa##N##_verify,                                             \
      KAT_DSA##N##_PK_SHA256, KAT_DSA##N##_SK_SHA256, KAT_DSA##N##_SIG_SHA256 }

static const pq_kem_t s_kems[] = {
    PQ_KEM_SET(512),
    PQ_KEM_SET(768),
    PQ_KEM_SET(1024),
};

static const pq_dsa_t s_dsas[] = {
    PQ_DSA_SET(44),
    PQ_DSA_SET(65),
    PQ_DSA_SET(87),
};

#define PQ_KEM_SETS (sizeof(s_kems) / sizeof(s_kems[0]))
#define PQ_DSA_SETS (sizeof(s_dsas) / sizeof(s_dsas[0]))

/* Sized for the largest parameter set. */
static uint8_t s_kpk[MLKEM1024_PUBLICKEYBYTES];
static uint8_t s_ksk[MLKEM1024_SECRETKEYBYTES];
static uint8_t s_ct[MLKEM1024_CIPHERTEXTBYTES];
static uint8_t s_ss[32];
static uint8_t s_ss2[32];

static uint8_t s_dpk[MLDSA87_PUBLICKEYBYTES];
static uint8_t s_dsk[MLDSA87_SECRETKEYBYTES];
static uint8_t s_sig[MLDSA87_BYTES];

#if PQ_FAST_MEM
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

/* Called by both libraries for every random byte they need. */
int randombytes(uint8_t *out, size_t outlen)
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
static void pq_call_on_stack(__attribute__((unused)) void *arg,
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
    OP_KEM_KEYPAIR_DERAND,
    OP_KEM_ENC_DERAND,
    OP_KEM_KEYPAIR,
    OP_KEM_ENC,
    OP_KEM_DEC,
    OP_DSA_KEYPAIR_INTERNAL,
    OP_DSA_SIGN_DETERMINISTIC,
    OP_DSA_KEYPAIR,
    OP_DSA_SIGN,
    OP_DSA_VERIFY,
} pq_op_t;

typedef struct {
    pq_op_t         op;
    const pq_kem_t *kem;
    const pq_dsa_t *dsa;
    const uint8_t  *msg;
    uint32_t        msg_len;
    int             rc;
    uint32_t        cycles;
} pq_job_t;

static void pq_job(void *p)
{
    pq_job_t *j = (pq_job_t *)p;
    const pq_kem_t *k = j->kem;
    const pq_dsa_t *d = j->dsa;
    static const uint8_t pre[2] = { 0, 0 };
    static const uint8_t rnd[32] = { 0 };
    uint64_t t0;
    uint64_t t1;
    int rc = -1;

    t0 = cycles_now();

    switch (j->op) {
    case OP_KEM_KEYPAIR_DERAND:
        rc = k->keypair_derand(s_kpk, s_ksk, KAT_KEM_SEED);
        break;
    case OP_KEM_ENC_DERAND:
        rc = k->enc_derand(s_ct, s_ss, s_kpk, KAT_KEM_COINS);
        break;
    case OP_KEM_KEYPAIR:
        rc = k->keypair(s_kpk, s_ksk);
        break;
    case OP_KEM_ENC:
        rc = k->enc(s_ct, s_ss, s_kpk);
        break;
    case OP_KEM_DEC:
        rc = k->dec(s_ss2, s_ct, s_ksk);
        break;
    case OP_DSA_KEYPAIR_INTERNAL:
        rc = d->keypair_internal(s_dpk, s_dsk, KAT_DSA_SEED);
        break;
    case OP_DSA_SIGN_DETERMINISTIC:
        rc = d->signature_internal(s_sig, j->msg, j->msg_len, pre, sizeof(pre),
                                   rnd, s_dsk, 0);
        break;
    case OP_DSA_KEYPAIR:
        rc = d->keypair(s_dpk, s_dsk);
        break;
    case OP_DSA_SIGN:
        rc = d->signature(s_sig, j->msg, j->msg_len, NULL, 0, s_dsk);
        break;
    case OP_DSA_VERIFY:
        rc = d->verify(s_sig, j->msg, j->msg_len, NULL, 0, s_dpk);
        break;
    }

    t1 = cycles_now();

    j->rc = rc;
    j->cycles = (t1 - t0) > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)(t1 - t0);
}

/* Runs one operation on the private stack, returns its result code. */
static int pq_run(pq_op_t op, const pq_kem_t *kem, const pq_dsa_t *dsa,
                  const uint8_t *msg, uint32_t msg_len,
                  uint32_t *cycles, uint32_t *stack_used)
{
    pq_job_t j;
    uint32_t i;
    uint32_t words = PQ_STACK_BYTES / 4;

    for (i = 0; i < words; i++)
        s_pq_stack[i] = PQ_STACK_FILL;

    j.op = op;
    j.kem = kem;
    j.dsa = dsa;
    j.msg = msg;
    j.msg_len = msg_len;
    j.rc = -1;
    j.cycles = 0;

    pq_call_on_stack(&j, pq_job, &s_pq_stack[words]);

    for (i = 0; i < words && s_pq_stack[i] == PQ_STACK_FILL; i++) {
    }

    if (cycles)
        *cycles = j.cycles;
    if (stack_used)
        *stack_used = (words - i) * 4;

    return j.rc;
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

static void print_time(uint32_t cycles)
{
    uint32_t us = cycles / cycles_per_us();

    mini_printf("%u.%03u ms", us / 1000u, us % 1000u);
}

static void known_kem(const pq_kem_t *k)
{
    uint32_t c;
    uint32_t st;
    int rc;

    rc = pq_run(OP_KEM_KEYPAIR_DERAND, k, NULL, NULL, 0, &c, &st);
    mini_printf("%s key pair from seed, public key", k->name);
    result(rc == 0 && sha256_is(s_kpk, k->pk_len, k->pk_sha));
    mini_printf("%s key pair from seed, secret key", k->name);
    result(sha256_is(s_ksk, k->sk_len, k->sk_sha));

    rc = pq_run(OP_KEM_ENC_DERAND, k, NULL, NULL, 0, &c, &st);
    mini_printf("%s encapsulate from coins, ciphertext", k->name);
    result(rc == 0 && sha256_is(s_ct, k->ct_len, k->ct_sha));
    mini_printf("%s encapsulate from coins, shared secret", k->name);
    result(same(s_ss, k->ss, sizeof(s_ss)));

    rc = pq_run(OP_KEM_DEC, k, NULL, NULL, 0, &c, &st);
    mini_printf("%s decapsulate, same shared secret", k->name);
    result(rc == 0 && same(s_ss2, k->ss, sizeof(s_ss2)));

    s_ct[0] ^= 1u;
    rc = pq_run(OP_KEM_DEC, k, NULL, NULL, 0, &c, &st);
    s_ct[0] ^= 1u;
    mini_printf("%s decapsulate changed ciphertext, implicit rejection", k->name);
    result(rc == 0 && same(s_ss2, k->ss_reject, sizeof(s_ss2)));
}

static void known_dsa(const pq_dsa_t *d)
{
    uint8_t m[sizeof(KAT_MESSAGE)];
    uint32_t c;
    uint32_t st;
    int rc;
    int a;
    int b;

    rc = pq_run(OP_DSA_KEYPAIR_INTERNAL, NULL, d, NULL, 0, &c, &st);
    mini_printf("%s key pair from seed, public key", d->name);
    result(rc == 0 && sha256_is(s_dpk, d->pk_len, d->pk_sha));
    mini_printf("%s key pair from seed, secret key", d->name);
    result(sha256_is(s_dsk, d->sk_len, d->sk_sha));

    rc = pq_run(OP_DSA_SIGN_DETERMINISTIC, NULL, d, KAT_MESSAGE,
                sizeof(KAT_MESSAGE), &c, &st);
    mini_printf("%s deterministic signature", d->name);
    result(rc == 0 && sha256_is(s_sig, d->sig_len, d->sig_sha));

    rc = pq_run(OP_DSA_VERIFY, NULL, d, KAT_MESSAGE, sizeof(KAT_MESSAGE), &c, &st);
    mini_printf("%s verify", d->name);
    result(rc == 0);

    memcpy(m, KAT_MESSAGE, sizeof(m));
    m[0] ^= 1u;
    a = pq_run(OP_DSA_VERIFY, NULL, d, m, sizeof(m), &c, &st);

    s_sig[100] ^= 1u;
    b = pq_run(OP_DSA_VERIFY, NULL, d, KAT_MESSAGE, sizeof(KAT_MESSAGE), &c, &st);
    s_sig[100] ^= 1u;

    mini_printf("%s rejects a changed message and a changed signature", d->name);
    result(a != 0 && b != 0);
}

static void known_answers(void)
{
    mini_printf("\r\nPart 1, known answers\r\n");

    for (uint32_t i = 0; i < PQ_KEM_SETS; i++)
        known_kem(&s_kems[i]);

    for (uint32_t i = 0; i < PQ_DSA_SETS; i++)
        known_dsa(&s_dsas[i]);
}

typedef struct {
    const char *set;
    const char *name;
    uint32_t    min;
    uint32_t    max;
    uint64_t    sum;
    uint32_t    stack;
    uint32_t    bad;
} pq_stat_t;

static void stat_start(pq_stat_t *s, const char *set, const char *name)
{
    s->set = set;
    s->name = name;
    s->min = 0xFFFFFFFFu;
    s->max = 0;
    s->sum = 0;
    s->stack = 0;
    s->bad = 0;
}

static void stat_add(pq_stat_t *s, uint32_t run, uint32_t cycles,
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

    mini_printf("  %s %s run %u of %u, %u cycles, ", s->set, s->name, run,
                PQ_RUNS, cycles);
    print_time(cycles);
    mini_printf("%s\r\n", ok ? "" : ", FAILED");
}

static void stat_print(const pq_stat_t *s)
{
    uint32_t mean = (uint32_t)(s->sum / PQ_RUNS);

    mini_printf("%s %s\r\n", s->set, s->name);
    mini_printf("  cycles least %u, mean %u, most %u\r\n", s->min, mean, s->max);
    mini_printf("  mean time ");
    print_time(mean);
    mini_printf(", stack %u bytes, failed runs %u\r\n", s->stack, s->bad);
}

static void benchmark(void)
{
    static const uint8_t msg[] = "Rovari PQ benchmark message";
    static pq_stat_t ks[PQ_KEM_SETS][3];
    static pq_stat_t ds[PQ_DSA_SETS][3];
    uint32_t bad = 0;
    uint32_t c;
    uint32_t st;
    int rc;

    mini_printf("\r\nPart 2, timing, %u runs each, TRNG randomness\r\n", PQ_RUNS);

    for (uint32_t i = 0; i < PQ_KEM_SETS; i++) {
        const pq_kem_t *k = &s_kems[i];

        stat_start(&ks[i][0], k->name, "key pair");
        stat_start(&ks[i][1], k->name, "encapsulate");
        stat_start(&ks[i][2], k->name, "decapsulate");

        for (uint32_t r = 1; r <= PQ_RUNS; r++) {
            rc = pq_run(OP_KEM_KEYPAIR, k, NULL, NULL, 0, &c, &st);
            stat_add(&ks[i][0], r, c, st, rc == 0);

            rc = pq_run(OP_KEM_ENC, k, NULL, NULL, 0, &c, &st);
            stat_add(&ks[i][1], r, c, st, rc == 0);

            rc = pq_run(OP_KEM_DEC, k, NULL, NULL, 0, &c, &st);
            stat_add(&ks[i][2], r, c, st, rc == 0 && same(s_ss, s_ss2, sizeof(s_ss)));
        }
    }

    for (uint32_t i = 0; i < PQ_DSA_SETS; i++) {
        const pq_dsa_t *d = &s_dsas[i];

        stat_start(&ds[i][0], d->name, "key pair");
        stat_start(&ds[i][1], d->name, "sign");
        stat_start(&ds[i][2], d->name, "verify");

        for (uint32_t r = 1; r <= PQ_RUNS; r++) {
            rc = pq_run(OP_DSA_KEYPAIR, NULL, d, NULL, 0, &c, &st);
            stat_add(&ds[i][0], r, c, st, rc == 0);

            rc = pq_run(OP_DSA_SIGN, NULL, d, msg, sizeof(msg) - 1, &c, &st);
            stat_add(&ds[i][1], r, c, st, rc == 0);

            rc = pq_run(OP_DSA_VERIFY, NULL, d, msg, sizeof(msg) - 1, &c, &st);
            stat_add(&ds[i][2], r, c, st, rc == 0);
        }
    }

    mini_printf("\r\nSummary, CPU at %u cycles per microsecond\r\n", cycles_per_us());

    for (uint32_t i = 0; i < PQ_KEM_SETS; i++) {
        for (uint32_t o = 0; o < 3; o++) {
            stat_print(&ks[i][o]);
            bad += ks[i][o].bad;
        }
    }

    for (uint32_t i = 0; i < PQ_DSA_SETS; i++) {
        for (uint32_t o = 0; o < 3; o++) {
            stat_print(&ds[i][o]);
            bad += ds[i][o].bad;
        }
    }

    mini_printf("All timed runs correct");
    result(bad == 0);
}

int main(void)
{
    bao_init();
    trng_init();
    sha256_init();

    mini_printf("\r\npq_bench, ML-KEM-512, 768, 1024 and ML-DSA-44, 65, 87\r\n");
    mini_printf("Keccak %s, SCE Keccak %s\r\n",
                PQ_KECCAK_ASM ? "RV32 assembly" : "portable C",
                PQ_SCE_KECCAK ? "on" : "off");
    mini_printf("ML-DSA NTT %s, ML-KEM NTT %s\r\n",
                PQ_NTT_ASM ? "RV32IM assembly" : "portable C",
                PQ_KEM_NTT_ASM ? "RV32IM assembly" : "portable C");
    mini_printf("memcpy and memset %s\r\n", PQ_FAST_MEM ? "word at a time" : "SDK");
    mini_printf("libraries at %s\r\n",
                PQ_LIB_OPT == 3 ? "-O3" : PQ_LIB_OPT == 2 ? "-O2" : "the build's level");
    mini_printf("cycle counter %u per microsecond\r\n", cycles_per_us());

    /* Start the BIO after the line above, or the clock calibration reads low */
#if PQ_BIO
    if (rovari_bio_setup() == 0)
        mini_printf("BIO cores on, matrix streams on four cores at 700 MHz\r\n");
    else
        mini_printf("BIO cores did not start, running without them\r\n");
#else
    mini_printf("BIO cores off\r\n");
#endif

    known_answers();
    benchmark();

    mini_printf("\r\npq_bench done, %u of %u PASS\r\n", s_pass, s_total);

    while (1) {
        delay_ms(1000);
    }

    return 0;
}
