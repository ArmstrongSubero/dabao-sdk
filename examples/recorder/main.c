/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Signed voice recorder with spoken commands
 * Records 8 bit 8 kHz audio to SD and signs each second with the board key.
 *
 * Spoken words
 *   1 off record   sign the audio but keep it out of the WAV
 *   2 on record    store audio again
 *   3 burn         twice in ten seconds, destroys the key and the words
 *   4 duress       sets a flag in each record after it
 *   5 to 12        free words, also used to unlock
 *
 * Hold the button at power up to enrol the words.
 * Three failed unlocks start a wait of 30 seconds that doubles up to an hour.
 *
 * Files
 *   RECnnnnn.WAV   the audio
 *   RECnnnnn.SIG   the public key and one signed record per block
 *   RECnnnnn.OTR   seconds kept off the record
 *
 * Wiring
 *   PC9 (ADC0) <-- microphone preamp, biased at 0.65 V, 0.3 to 1.0 V
 *   PB1 (BIO1) <-- NEO 6M TX
 *   PB3        <-- record button to ground
 *   PB2        --> LED --> 330R --> GND
 *   PC0 SD CLK, PC1 SD MOSI, PC2 SD MISO, PC3 SD CS
 *   PB14 (TX)  --> USB serial RX
 */

#include "bao.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/rram.h"
#include "hardware/sha.h"
#include "hardware/timer.h"
#include "hardware/trng.h"
#include "hardware/uart.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/udma.h"
#include "bao_keyvault.h"
#include "bio_uart_rx.h"
#include "ff.h"
#include "diskio.h"

#include <math.h>

float sqrtf(float x);
float logf(float x);

#include "voicercg/vr_fft.c"
#include "voicercg/vr_mfcc.c"
#include "voicercg/vr_dtw.c"
#include "voicercg/vr_vad.c"
#include "voicercg/vr_pipeline.c"
#include "voice_cmd.h"

#define SAMPLE_RATE     8000u
#define BLOCK_SAMPLES   8000u
#define RING_SIZE       32768u
#define GPS_FIELD       48u
#define GPS_BIO_PIN     1u
#define GPS_BAUD        9600u
#define MAX_BLOCKS      3600u
#define RECORD_SIZE     184u

#define WORD_OFF        0u
#define WORD_ON         1u
#define WORD_BURN       2u
#define WORD_DURESS     3u
#define WORD_FREE       4u

#define NOTE_WITHHELD   0x01u
#define NOTE_DURESS     0x02u
#define NOTE_VOICE      0x04u

#define STORE_BASE      0x603A0000u
#define LOCK_BASE       0x603AF000u
#define LOCK_MAGIC      0x4B434F4Cu
#define LOCK_FREE_TRIES 3u
#define LOCK_FIRST_MS   30000u
#define LOCK_MAX_MS     3600000u
#define BURN_WINDOW_MS  10000u
#define HEARD_NOTHING   0xFEu
#define BUTTON_TICKS    160u

/*
 * Set to 1 and flash once if the owner cannot unlock the board.
 * This destroys the identity key and the words.
 */
#define RESET_VOICE     0

/* Set to 0 to build without the GPS receiver. */
#ifndef GPS_ENABLE
#define GPS_ENABLE      1
#endif

#define ADC_RX_SADDR    REG32(UDMA_ADC_BASE + 0x00)
#define ADC_RX_SIZE     REG32(UDMA_ADC_BASE + 0x04)
#define ADC_RX_CFG      REG32(UDMA_ADC_BASE + 0x08)
#define ADC_CR_CFG      REG32(UDMA_ADC_BASE + 0x10)

static uint32_t adc_word __attribute__((section(".dma_buffers")));

static uint16_t ring[RING_SIZE];
static volatile uint32_t ring_count;
static uint32_t rec_read;
static uint32_t vc_read;
static uint32_t overruns;
static volatile uint32_t padded;
static uint32_t tick_ms0;
static uint32_t button_low;
static volatile uint32_t button_hits;

#if GPS_ENABLE
static char gps_line[96];
static uint32_t gps_len;
#endif
static char gps_fix[GPS_FIELD];
static volatile uint32_t gps_seq;

static uint8_t block[BLOCK_SAMPLES];
static FATFS fs;
static FIL wav, sig, otr;

static uint32_t enrolled;
static uint32_t unlocked;
static uint32_t voice_passed;
static uint32_t withhold;
static uint32_t duress;
static uint32_t burn_now;
static uint32_t burn_armed;
static uint32_t burn_at;
static uint32_t in_recording;
static uint32_t note_word = VC_NONE;
static uint32_t note_dist;

static const char *const word_name[VC_WORDS] = {
    "off record", "on record", "burn", "duress",
    "alpha", "bravo", "charlie", "delta",
    "echo", "foxtrot", "golf", "hotel",
};

static struct {
    uint32_t magic;
    uint32_t fails;
} lock;
static uint32_t lock_from_ms;

/* The two maths calls voicercg needs, for a build without libm */

float sqrtf(float x)
{
    union { float f; uint32_t u; } v;
    float y;

    if (!(x > 0.0f)) {
        return 0.0f;
    }
    v.f = x;
    v.u = (v.u >> 1) + 0x1FC00000u;
    y = v.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}

float logf(float x)
{
    union { float f; uint32_t u; } v;
    int32_t e;
    float s, s2;

    if (!(x > 0.0f)) {
        return -87.0f;
    }
    v.f = x;
    e = (int32_t)((v.u >> 23) & 0xFFu) - 127;
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
    if (v.f > 1.41421356f) {
        v.f *= 0.5f;
        e++;
    }
    s = (v.f - 1.0f) / (v.f + 1.0f);
    s2 = s * s;
    s = 2.0f * s * (1.0f + s2 * (0.33333333f
        + s2 * (0.2f + s2 * 0.14285714f)));
    return s + (float)e * 0.69314718f;
}

/* ADC: switched on once, then one conversion per timer tick */

static void adc_fast_start(void)
{
    uint32_t div = (uart_get_perclk() + 1999999u) / 2000000u;

    adc_init();

    ADC_CR_CFG = 0;
    ADC_CR_CFG = 1u << 15;
    ADC_CR_CFG |= 1u << 13;
    delay_us(10);
    ADC_CR_CFG |= (1u << 0) | (1u << 2) | (1u << 3);
    delay_us(1);
    ADC_CR_CFG |= 1u << 14;
    delay_us(90);
    ADC_CR_CFG |= 1u << 24;
    ADC_CR_CFG |= ((div - 1u) << 16) | (16u << 8);
}

static inline void adc_convert(void)
{
    ADC_RX_CFG = 1u << 5;
    ADC_RX_SADDR = (uint32_t)(uintptr_t)&adc_word;
    ADC_RX_SIZE = 4;
    ADC_RX_CFG = (2u << 1) | (1u << 4);
}

/* GPS: keeps the newest valid RMC fix as text */

#if GPS_ENABLE
static uint32_t hex_value(char c)
{
    if (c >= '0' && c <= '9') {
        return (uint32_t)(c - '0');
    }
    if (c >= 'A' && c <= 'F') {
        return (uint32_t)(c - 'A') + 10u;
    }
    return 0xFFu;
}

static const char *gps_field_at(uint32_t n)
{
    const char *p = gps_line;

    while (n != 0u && *p != '\0') {
        if (*p == ',') {
            n--;
        }
        p++;
    }
    return p;
}

static uint32_t gps_put(uint32_t at, const char *p, uint32_t max)
{
    while (max != 0u && *p != ',' && *p != '*' && *p != '\0'
           && at < GPS_FIELD - 1u) {
        gps_fix[at++] = *p++;
        max--;
    }
    return at;
}

static void gps_sentence(void)
{
    uint32_t i, sum = 0, at = 0;

    if (gps_len < 12u || gps_line[0] != '$' || gps_line[3] != 'R'
        || gps_line[4] != 'M' || gps_line[5] != 'C') {
        return;
    }
    for (i = 1; i < gps_len && gps_line[i] != '*'; i++) {
        sum ^= (uint8_t)gps_line[i];
    }
    if (i + 2u >= gps_len
        || sum != ((hex_value(gps_line[i + 1u]) << 4)
                   | hex_value(gps_line[i + 2u]))) {
        return;
    }

    gps_seq++;
    for (i = 0; i < GPS_FIELD; i++) {
        gps_fix[i] = '\0';
    }
    if (*gps_field_at(2) != 'A') {
        gps_fix[0] = 'N';
        gps_fix[1] = 'O';
        gps_fix[2] = 'F';
        gps_fix[3] = 'I';
        gps_fix[4] = 'X';
    } else {
        at = gps_put(at, gps_field_at(9), 6);
        gps_fix[at++] = ' ';
        at = gps_put(at, gps_field_at(1), 6);
        gps_fix[at++] = ' ';
        at = gps_put(at, gps_field_at(3), 10);
        at = gps_put(at, gps_field_at(4), 1);
        gps_fix[at++] = ' ';
        at = gps_put(at, gps_field_at(5), 11);
        at = gps_put(at, gps_field_at(6), 1);
    }
    gps_seq++;
}

static void gps_byte(char c)
{
    if (c == '$') {
        gps_len = 0;
    }
    if (c == '\r' || c == '\n') {
        if (gps_len != 0u) {
            gps_line[gps_len] = '\0';
            gps_sentence();
        }
        gps_len = 0;
        return;
    }
    if (gps_len < sizeof(gps_line) - 1u) {
        gps_line[gps_len++] = c;
    }
}

#endif

static void gps_copy(uint8_t out[GPS_FIELD])
{
    uint32_t seq, i;

    do {
        seq = gps_seq;
        for (i = 0; i < GPS_FIELD; i++) {
            out[i] = (uint8_t)gps_fix[i];
        }
    } while ((seq & 1u) != 0u || seq != gps_seq);
}

/* 8 kHz tick: take the finished conversion, start the next one */

static void on_tick(uint32_t pending)
{
    uint32_t raw = adc_word & 1023u;
    uint32_t due = ((uint32_t)millis() - tick_ms0) * (SAMPLE_RATE / 1000u);

    (void)pending;
    adc_convert();

    ring[ring_count % RING_SIZE] = (uint16_t)raw;
    ring_count++;

    /* a tick that came while interrupts were held off is made up here */
    while ((int32_t)(due - ring_count) > 8) {
        ring[ring_count % RING_SIZE] = (uint16_t)raw;
        ring_count++;
        padded++;
    }

    if (gpio_get(GPIO_PORT_B, 3)) {
        button_low = 0;
    } else if (button_low < BUTTON_TICKS && ++button_low == BUTTON_TICKS) {
        button_hits++;
    }

#if GPS_ENABLE
    while (bio_uart_rx_ready()) {
        gps_byte((char)bio_uart_rx_get());
    }
#endif
}

static uint32_t now_ms(void)
{
    return ring_count / (SAMPLE_RATE / 1000u);
}

static void tick_start(void)
{
    uint32_t cycles = ACLK_HZ / SAMPLE_RATE;

    TIMER0_EN = 0;
    TIMER0_EV_ENABLE = 0;
    TIMER0_EV_PENDING = 1;
    memory_fence();
    TIMER0_LOAD = cycles;
    TIMER0_RELOAD = cycles;
    TIMER0_EV_ENABLE = 1;
    memory_fence();

    tick_ms0 = (uint32_t)millis();
    csr_write_mim(csr_read_mim() | (1 << TIMER0_IRQ));
    __asm__ volatile ("csrs " BAO_CSR_IE ", %0" :: "r"(1 << BAO_EXT_IE_BIT));
    __asm__ volatile ("csrsi " BAO_CSR_STATUS ", " BAO_STATUS_IE_IMM);
    TIMER0_EN = 1;
}

static void fail(const char *what)
{
    mini_printf("stopped: %s\r\n", what);
    while (1) {
        gpio_toggle(GPIO_PORT_B, 2);
        delay_ms(100);
    }
}

/* The tick counts a press after 20 ms, so none are missed */
static int pressed(void)
{
    static uint32_t seen;
    uint32_t hits = button_hits;
    int hit = hits != seen;

    seen = hits;
    return hit;
}

/* Enrolled words: kept in storage RRAM */

static void store_load(void)
{
    rram_read(STORE_BASE, (uint8_t *)&vc_store, sizeof(vc_store));
    enrolled = vc_store.magic == VC_STORE_MAGIC
               && vc_store.have == (1u << VC_WORDS) - 1u;
    if (!enrolled) {
        vc_store.magic = 0;
        vc_store.have = 0;
    }
}

static int store_save(void)
{
    const uint8_t *p = (const uint8_t *)&vc_store;
    uint32_t at, n;

    for (at = 0; at < sizeof(vc_store); at += n) {
        n = sizeof(vc_store) - at;
        if (n > 1024u) {
            n = 1024u;
        }
        if (rram_write(STORE_BASE + at, p + at, n) != 0) {
            return -1;
        }
    }
    return 0;
}

static void store_wipe(void)
{
    uint32_t i;
    uint8_t *p = (uint8_t *)&vc_store;

    for (i = 0; i < sizeof(vc_store); i++) {
        p[i] = 0;
    }
    store_save();
    enrolled = 0;
}

/* Listener: feeds new samples to the word cutter */

static void listen_sync(void)
{
    vc_read = ring_count;
    vc_reset();
}

static int listen_step(void)
{
    uint32_t n = ring_count;

    if (n - vc_read > RING_SIZE - 64u) {
        listen_sync();
        return 0;
    }
    while (vc_read != n) {
        uint32_t raw = ring[vc_read % RING_SIZE];

        vc_read++;
        if (vc_feed(raw)) {
            return vc_measure() == 0;
        }
    }
    return 0;
}

static uint32_t hear(uint32_t timeout_ms, uint32_t *dist)
{
    uint32_t start = now_ms();

    while (now_ms() - start < timeout_ms) {
        if (listen_step()) {
            return vc_match(dist);
        }
    }
    return HEARD_NOTHING;
}

static void burn(void)
{
    int gone = keyvault_destroy(KEYVAULT_DESTROY_MAGIC) == KEYVAULT_OK;

    store_wipe();
    gpio_put(GPIO_PORT_B, 2, false);
    if (!gone || keyvault_status() != KEYVAULT_EMPTY) {
        fail("the key was not destroyed");
    }
    mini_printf("identity destroyed\r\n");
    while (1) {
    }
}

static void on_word(uint32_t word, uint32_t dist)
{
    mini_printf("heard word %u (%u)\r\n", word + 1u, dist);

    if (in_recording && note_word == VC_NONE) {
        note_word = word;
        note_dist = dist > 255u ? 255u : dist;
    }
    if (word == WORD_OFF && in_recording) {
        withhold = 1;
    }
    if (word == WORD_ON) {
        withhold = 0;
    }
    if (word == WORD_DURESS) {
        duress = 1;
    }
    if (word != WORD_BURN) {
        return;
    }
    if (burn_armed && now_ms() - burn_at < BURN_WINDOW_MS) {
        burn_now = 1;
        return;
    }
    burn_armed = 1;
    burn_at = now_ms();
    mini_printf("say it again to burn\r\n");
}

static void listen(void)
{
    uint32_t dist = 0, word;

    if (!enrolled || !listen_step()) {
        return;
    }
    word = vc_match(&dist);
    if (word != VC_NONE) {
        on_word(word, dist);
    } else {
        mini_printf("not a known word (%u)\r\n", dist);
    }
}

/* Unlock: three of the free words, order from the TRNG */

static void blink(uint32_t times)
{
    while (times--) {
        gpio_put(GPIO_PORT_B, 2, true);
        delay_ms(150);
        gpio_put(GPIO_PORT_B, 2, false);
        delay_ms(250);
    }
}

static int challenge(void)
{
    uint32_t order[VC_WORDS - WORD_FREE];
    uint32_t count = VC_WORDS - WORD_FREE;
    uint32_t i, j, t, word, dist, misses = 0;

    for (i = 0; i < count; i++) {
        order[i] = WORD_FREE + i;
    }
    for (i = 0; i < 3u; i++) {
        j = i + trng_random() % (count - i);
        t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
    mini_printf("say: %s, %s, %s\r\n", word_name[order[0]],
                word_name[order[1]], word_name[order[2]]);
    for (i = 0; i < 3u; i++) {
        blink(order[i] - WORD_FREE + 1u);
        delay_ms(500);
    }

    listen_sync();
    for (i = 0; i < 3u; ) {
        word = hear(8000, &dist);
        if (word == HEARD_NOTHING) {
            mini_printf("too slow\r\n");
            return 0;
        }
        if (word == VC_NONE || dist > VC_STRICT) {
            mini_printf("not close enough (%u)\r\n", dist);
            if (++misses >= 3u) {
                return 0;
            }
            continue;
        }
        if (word != order[i]) {
            mini_printf("wrong word\r\n");
            return 0;
        }
        mini_printf("word %u of 3 right (%u)\r\n", i + 1u, dist);
        blink(1);
        listen_sync();
        i++;
    }
    return 1;
}

/* Tries are counted before they start, a power cut still costs one */

static void lock_load(void)
{
    rram_read(LOCK_BASE, (uint8_t *)&lock, sizeof(lock));
    if (lock.magic != LOCK_MAGIC) {
        lock.magic = LOCK_MAGIC;
        lock.fails = 0;
    }
}

static void lock_save(void)
{
    rram_write(LOCK_BASE, (const uint8_t *)&lock, sizeof(lock));
}

static uint32_t lock_wait_ms(void)
{
    uint32_t steps, wait;

    if (lock.fails < LOCK_FREE_TRIES) {
        return 0;
    }
    steps = lock.fails - LOCK_FREE_TRIES;
    if (steps > 7u) {
        return LOCK_MAX_MS;
    }
    wait = LOCK_FIRST_MS << steps;
    return wait > LOCK_MAX_MS ? LOCK_MAX_MS : wait;
}

static int unlock(void)
{
    uint32_t wait = lock_wait_ms();
    uint32_t since = now_ms() - lock_from_ms;
    int ok;

    if (since < wait) {
        mini_printf("locked out, wait %u s\r\n",
                    (wait - since + 999u) / 1000u);
        return 0;
    }
    lock.fails++;
    lock_save();

    ok = challenge();
    if (ok) {
        lock.fails = 0;
        lock_save();
    } else {
        lock_from_ms = now_ms();
    }
    return ok;
}

/* Enrolment: each word twice, the two takes have to agree */

static void take(void)
{
    gpio_put(GPIO_PORT_B, 2, true);
    listen_sync();
    while (!listen_step()) {
    }
    gpio_put(GPIO_PORT_B, 2, false);
}

static void enrol(void)
{
    uint32_t w, d, other, near;

    vc_store.magic = 0;
    vc_store.have = 0;
    for (w = 0; w < VC_WORDS; ) {
        mini_printf("word %u, %s: say it\r\n", w + 1u, word_name[w]);
        take();
        vc_enrol(w, 0);
        mini_printf("again\r\n");
        take();
        d = vr_match(&vc_first, &vc_input);
        if (d > VC_TAKES_AGREE) {
            mini_printf("the two did not match (%u)\r\n", d);
            continue;
        }
        vc_enrol(w, 1);

        near = VC_NONE;
        for (other = 0; other < w; other++) {
            if (vr_match(&vc_store.word[w], &vc_store.word[other])
                <= VC_TWIN_LIMIT) {
                near = other;
            }
        }
        if (near != VC_NONE) {
            vc_store.have &= ~(1u << w);
            mini_printf("too close to word %u, choose another\r\n",
                        near + 1u);
            continue;
        }
        mini_printf("kept (%u)\r\n", d);
        w++;
    }
    if (store_save() != 0) {
        fail("could not store the words");
    }
    enrolled = 1;
    mini_printf("words stored\r\n");
}

/* Files */

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int wav_header(uint32_t samples)
{
    static const uint8_t fixed[44] = {
        'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
        0x40, 0x1F, 0, 0, 0x40, 0x1F, 0, 0, 1, 0, 8, 0,
        'd', 'a', 't', 'a', 0, 0, 0, 0,
    };
    uint8_t h[44];
    UINT done;
    uint32_t i;

    for (i = 0; i < 44u; i++) {
        h[i] = fixed[i];
    }
    put32(&h[4], 36u + samples);
    put32(&h[40], samples);
    if (f_lseek(&wav, 0) != FR_OK) {
        return -1;
    }
    if (f_write(&wav, h, 44, &done) != FR_OK || done != 44u) {
        return -1;
    }
    return f_lseek(&wav, 44u + samples) == FR_OK ? 0 : -1;
}

static void name(char *out, uint32_t n, const char *ext)
{
    uint32_t i;

    out[0] = 'R';
    out[1] = 'E';
    out[2] = 'C';
    for (i = 0; i < 5u; i++) {
        out[7u - i] = (char)('0' + n % 10u);
        n /= 10u;
    }
    out[8] = '.';
    out[9] = ext[0];
    out[10] = ext[1];
    out[11] = ext[2];
    out[12] = '\0';
}

static int open_files(uint32_t *number)
{
    char path[13];
    FILINFO info;
    uint32_t n;

    for (n = 1; n < 100000u; n++) {
        name(path, n, "WAV");
        if (f_stat(path, &info) != FR_OK) {
            break;
        }
    }
    if (f_open(&wav, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        return -1;
    }
    name(path, n, "SIG");
    if (f_open(&sig, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        f_close(&wav);
        return -1;
    }
    name(path, n, "OTR");
    f_unlink(path);
    *number = n;
    return wav_header(0);
}

/* One signed record: number, GPS, notes, audio hash, hash, signature */

static int write_record(uint32_t index, const uint8_t gps[GPS_FIELD],
                        const uint8_t notes[4], const uint8_t audio[32],
                        const uint8_t hash[32])
{
    uint8_t rec[RECORD_SIZE];
    UINT done;
    uint32_t i;

    put32(rec, index);
    for (i = 0; i < GPS_FIELD; i++) {
        rec[4u + i] = gps[i];
    }
    for (i = 0; i < 4u; i++) {
        rec[52u + i] = notes[i];
    }
    for (i = 0; i < 32u; i++) {
        rec[56u + i] = audio[i];
        rec[88u + i] = hash[i];
    }
    if (keyvault_sign_hash(hash, &rec[120]) != KEYVAULT_OK) {
        return -1;
    }
    if (f_write(&sig, rec, sizeof(rec), &done) != FR_OK
        || done != sizeof(rec)) {
        return -1;
    }
    return 0;
}

static void take_block(void)
{
    uint32_t i, lost;

    lost = ring_count - rec_read;
    if (lost > RING_SIZE) {
        lost -= RING_SIZE;
        overruns += lost;
        rec_read += lost;
    }
    for (i = 0; i < BLOCK_SAMPLES; i++) {
        int32_t s = (((int32_t)ring[rec_read % RING_SIZE] - 254) * 110) >> 8;

        if (s < 0) {
            s = 0;
        }
        if (s > 255) {
            s = 255;
        }
        block[i] = (uint8_t)s;
        rec_read++;
    }
}

static int keep_aside(uint32_t number, uint32_t index)
{
    static uint32_t open_for;
    char path[13];
    uint8_t le[4];
    UINT done;

    if (open_for != number) {
        name(path, number, "OTR");
        if (f_open(&otr, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
            return -1;
        }
        open_for = number;
    }
    put32(le, index);
    if (f_write(&otr, le, 4, &done) != FR_OK
        || f_write(&otr, block, BLOCK_SAMPLES, &done) != FR_OK
        || done != BLOCK_SAMPLES) {
        return -1;
    }
    return f_sync(&otr) == FR_OK ? 0 : -1;
}

static void record(void)
{
    static const uint8_t magic[8] = { 'B', 'A', 'O', 'R', 'E', 'C', '2', 0 };
    static const uint8_t end[3] = { 'E', 'N', 'D' };
    uint8_t pub[64], prev[32], audio[32], gps[GPS_FIELD], le[4], notes[4];
    sha256_ctx_t ctx;
    uint32_t number = 0, blocks = 0, kept_aside = 0, pad0, i;
    UINT done;
    int stop = 0;

    if (keyvault_public_key(pub) != KEYVAULT_OK) {
        fail("no identity key");
    }
    if (open_files(&number) != 0) {
        fail("cannot create the files");
    }
    if (f_write(&sig, magic, 8, &done) != FR_OK
        || f_write(&sig, pub, 64, &done) != FR_OK) {
        fail("SD write");
    }

    sha256_stream_init(&ctx);
    sha256_stream_update(&ctx, magic, 8);
    sha256_stream_update(&ctx, pub, 64);
    sha256_stream_final(&ctx, prev);

    mini_printf("recording %u\r\n", number);
    gpio_put(GPIO_PORT_B, 2, true);
    rec_read = ring_count;
    overruns = 0;
    pad0 = padded;
    withhold = 0;
    note_word = VC_NONE;
    in_recording = 1;
    listen_sync();

    while (!stop || blocks == 0u) {
        listen();
        if (pressed() || burn_now || blocks >= MAX_BLOCKS) {
            stop = 1;
        }
        if (ring_count - rec_read < BLOCK_SAMPLES) {
            continue;
        }
        take_block();
        gps_copy(gps);
        put32(le, blocks);
        notes[0] = (uint8_t)((withhold ? NOTE_WITHHELD : 0u)
                             | (duress ? NOTE_DURESS : 0u)
                             | (voice_passed ? NOTE_VOICE : 0u));
        notes[1] = (uint8_t)note_word;
        notes[2] = (uint8_t)(note_word == VC_NONE ? 0u : note_dist);
        notes[3] = 0;
        note_word = VC_NONE;

        sha256_stream_init(&ctx);
        sha256_stream_update(&ctx, block, BLOCK_SAMPLES);
        sha256_stream_final(&ctx, audio);

        sha256_stream_init(&ctx);
        sha256_stream_update(&ctx, prev, 32);
        sha256_stream_update(&ctx, le, 4);
        sha256_stream_update(&ctx, gps, GPS_FIELD);
        sha256_stream_update(&ctx, notes, 4);
        sha256_stream_update(&ctx, audio, 32);
        sha256_stream_final(&ctx, prev);

        if (notes[0] & NOTE_WITHHELD) {
            if (keep_aside(number, blocks) != 0) {
                fail("SD write");
            }
            kept_aside++;
            for (i = 0; i < BLOCK_SAMPLES; i++) {
                block[i] = 0x80;
            }
        }
        if (f_write(&wav, block, BLOCK_SAMPLES, &done) != FR_OK
            || done != BLOCK_SAMPLES) {
            fail("SD write");
        }
        if (write_record(blocks, gps, notes, audio, prev) != 0) {
            fail("signing");
        }
        if (wav_header((blocks + 1u) * BLOCK_SAMPLES) != 0
            || f_sync(&wav) != FR_OK || f_sync(&sig) != FR_OK) {
            fail("SD write");
        }
        mini_printf("block %u signed%s, %s\r\n", blocks,
                    (notes[0] & NOTE_WITHHELD) ? ", withheld" : "",
                    gps[0] ? (const char *)gps : "no GPS yet");
        blocks++;
    }
    in_recording = 0;

    for (i = 0; i < GPS_FIELD; i++) {
        gps[i] = 0;
    }
    for (i = 0; i < 32u; i++) {
        audio[i] = 0;
    }
    for (i = 0; i < 4u; i++) {
        notes[i] = 0;
    }
    gps[0] = 'E';
    gps[1] = 'N';
    gps[2] = 'D';
    put32(le, blocks);
    sha256_stream_init(&ctx);
    sha256_stream_update(&ctx, prev, 32);
    sha256_stream_update(&ctx, end, 3);
    sha256_stream_update(&ctx, le, 4);
    sha256_stream_final(&ctx, prev);
    if (write_record(0xFFFFFFFFu, gps, notes, audio, prev) != 0) {
        fail("signing");
    }

    if (wav_header(blocks * BLOCK_SAMPLES) != 0) {
        fail("SD write");
    }
    if (f_close(&wav) != FR_OK || f_close(&sig) != FR_OK) {
        fail("SD write");
    }
    if (kept_aside != 0u && f_close(&otr) != FR_OK) {
        fail("SD write");
    }
    gpio_put(GPIO_PORT_B, 2, false);
    mini_printf("saved %u, %u seconds, %u withheld, %u samples lost, "
                "%u made up\r\n",
                number, blocks, kept_aside, overruns, padded - pad0);
    if (burn_now) {
        burn();
    }
}

static void show_device(void)
{
    uint8_t pub[64], digest[32];
    sha256_ctx_t ctx;
    uint32_t i;

    if (keyvault_status() == KEYVAULT_EMPTY) {
        mini_printf("making the identity key\r\n");
        keyvault_generate();
    }
    if (keyvault_public_key(pub) != KEYVAULT_OK) {
        fail("no identity key");
    }
    sha256_stream_init(&ctx);
    sha256_stream_update(&ctx, pub, 64);
    sha256_stream_final(&ctx, digest);
    mini_printf("device ");
    for (i = 0; i < 8u; i++) {
        mini_printf("%02x", digest[i]);
    }
    mini_printf("\r\n");

    /* First signature sets up the PKE clock, so spend it before the audio */
    if (keyvault_sign_hash(digest, pub) != KEYVAULT_OK) {
        fail("signing");
    }
}

int main(void)
{
    bao_init();
    mini_printf("\r\nSigned voice recorder\r\n");

    gpio_init(GPIO_PORT_B, 2);
    gpio_set_dir(GPIO_PORT_B, 2, true);
    gpio_init(GPIO_PORT_B, 3);
    gpio_set_dir(GPIO_PORT_B, 3, false);
    gpio_pull_up(GPIO_PORT_B, 3);
    trng_init();

#if RESET_VOICE
    keyvault_destroy(KEYVAULT_DESTROY_MAGIC);
    store_wipe();
    lock.magic = LOCK_MAGIC;
    lock.fails = 0;
    lock_save();
    mini_printf("key and words cleared\r\n");
#endif

    show_device();
    store_load();
    lock_load();

    if ((disk_initialize(0) & STA_NOINIT) || f_mount(&fs, "", 1) != FR_OK) {
        fail("no SD card");
    }

#if GPS_ENABLE
    bio_uart_rx_init(GPS_BIO_PIN, GPS_BAUD);
#endif
    adc_fast_start();
    adc_convert();
    irq_init();
    irq_set_handler(IRQ_TIMER0, on_tick);
    tick_start();

    if (!gpio_get(GPIO_PORT_B, 3)) {
        mini_printf("enrolment\r\n");
        while (!gpio_get(GPIO_PORT_B, 3)) {
        }
        if (enrolled && !unlock()) {
            fail("challenge not passed");
        }
        enrol();
    }
    (void)pressed();

    unlocked = !enrolled;
    mini_printf(enrolled ? "locked, press the button\r\n"
                         : "no words enrolled, press the button to record\r\n");
    listen_sync();
    while (1) {
        if (pressed()) {
            if (!unlocked) {
                unlocked = (uint32_t)unlock();
                voice_passed = unlocked;
                mini_printf(unlocked ? "unlocked, press the button to record\r\n"
                                     : "still locked\r\n");
                (void)pressed();
                listen_sync();
                continue;
            }
            record();
            (void)pressed();
            mini_printf("press the button to record\r\n");
            listen_sync();
        }
        if (unlocked) {
            listen();
            if (burn_now) {
                burn();
            }
        }
        delay_ms(2);
    }
}
