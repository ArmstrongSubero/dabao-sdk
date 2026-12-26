/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Low and full speed USB host on one BIO core
 * The BIO programs are bio_usbh.s and bio_usbhf.s, built with biotool.
 * Low speed bits are handled on the core, full speed bits here.
 */

#include <string.h>

#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"

#define EV_CMD          (1u << 21)
#define EV_KEEPALIVE    (1u << 22)
#define EV_DONE         (1u << 23)

#define F_EXPECT        (1u << 22)
#define F_AUTOACK       (1u << 23)
#define T_RESET         (1u << 24)
#define T_LINE          (2u << 24)

#define R_TIMEOUT       0x100u
#define R_BADSTART      0x200u
#define R_UNALIGNED     0x80u
#define R_ACKED         0x1000u
#define R_RESET         0x2000u
#define R_LINE          0x4000u

#define PID_OUT         0xE1
#define PID_IN          0x69
#define PID_SETUP       0x2D
#define PID_DATA0       0xC3
#define PID_DATA1       0x4B
#define PID_ACK         0xD2
#define PID_NAK         0x5A
#define PID_STALL       0x1E

#define NAK_LIMIT       400     /* frames to keep asking a busy device */
#define TRIES           3

#define RXMAX           70      /* PID, 64 bytes, CRC and room */
#define TXMAX           67      /* PID, 64 bytes and CRC */
#define BULK_NAK_LIMIT  40000   /* tries on a busy bulk endpoint, about 2 s */

#define FS_DIV_INT      58      /* 700 MHz / 12 Mbit/s = 58.33 */
#define FS_DIV_FRAC     85
#define FS_T            350     /* a bit, in sixths of a clock cycle */
#define FS_WORDS        512
#define FS_TXWORDS      160     /* the core's send buffer, 0x500 to 0x77F */
#define FS_R_COUNT      0x3FFu
#define FS_R_TIMEOUT    0x10000u
#define FS_R_ACKED      0x20000u
#define FS_R_RESET      0x40000u
#define FS_R_LINE       0x8000u
#define FS_R_SHORT      0x100000u
#define FS_T_PATTERN    (3u << 24)

static const uint32_t usbh_code[] = {
#include "bio_usbh_code.inc"
};

static const uint32_t usbhf_code[] = {
#include "bio_usbhf_code.inc"
};

static int s_full;
static int s_mps = 8;
static int s_count;
static uint32_t s_samples[FS_WORDS];
static uint8_t s_bits[760];

static bio_usbh_stats_t s_stats;
static uint32_t s_dp, s_dm;
static int s_running;

static uint16_t crc16(const uint8_t *d, int n) {
    uint16_t c = 0xFFFF;
    for (int i = 0; i < n; i++) {
        c ^= d[i];
        for (int j = 0; j < 8; j++) {
            c = (c & 1) ? (uint16_t)((c >> 1) ^ 0xA001) : (uint16_t)(c >> 1);
        }
    }
    return (uint16_t)~c;
}

static uint8_t crc5(uint16_t v) {
    uint8_t c = 0x1F;
    for (int i = 0; i < 11; i++) {
        uint8_t b = (uint8_t)((v >> i) & 1);
        c = ((c ^ b) & 1) ? (uint8_t)((c >> 1) ^ 0x14) : (uint8_t)(c >> 1);
    }
    return (uint8_t)(~c & 0x1F);
}

static void token(uint8_t *p, uint8_t pid, uint8_t addr, uint8_t ep) {
    uint16_t v = (uint16_t)((addr & 0x7F) | ((ep & 0xF) << 7));
    p[0] = pid;
    p[1] = (uint8_t)v;
    p[2] = (uint8_t)((v >> 8) | (crc5(v) << 3));
}

static int data_packet(uint8_t *p, int toggle, const uint8_t *d, int n) {
    uint16_t c = crc16(d, n);
    p[0] = toggle ? PID_DATA1 : PID_DATA0;
    if (n > 0) {
        memcpy(p + 1, d, (size_t)n);
    }
    p[1 + n] = (uint8_t)c;
    p[2 + n] = (uint8_t)(c >> 8);
    return n + 3;
}

static void drain(void) {
    while (bio_fifo_level(3) > 0) {
        (void)bio_pop_fifo3();
    }
}


// full speed: patterns out, samples back

static void push_wait(uint32_t w) {
    for (int i = 0; i < 20000 && bio_fifo_level(3) >= BIO_FIFO_DEPTH; i++) {
    }
    bio_push_fifo3(w);
}

// Turn a packet into line patterns, with SYNC, stuffing and end of packet
static int fs_pattern(uint32_t *words, const uint8_t *p, int n, int behind) {
    uint8_t lv[8 + TXMAX * 8 + (8 + TXMAX * 8) / 6 + 4];
    int count = 0, ones = 0, level = 1;
    uint32_t lo = s_dp < s_dm ? s_dp : s_dm;
    uint32_t j = s_dp < s_dm ? 1u : 2u;
    uint32_t k = 3u - j;
    for (int i = -1; i < n; i++) {
        uint8_t byte = i < 0 ? 0x80 : p[i];
        for (int b = 0; b < 8; b++) {
            if ((byte >> b) & 1) {
                ones++;
            } else {
                level = !level;
                ones = 0;
            }
            lv[count++] = (uint8_t)(level ? j : k);
            if (ones == 6) {
                level = !level;
                ones = 0;
                lv[count++] = (uint8_t)(level ? j : k);
            }
        }
    }
    lv[count++] = 0;
    lv[count++] = 0;
    lv[count++] = (uint8_t)j;
    int pad = (8 - count % 8) % 8;
    int nw = (count + pad) / 8;
    int lead = behind ? 0 : pad;
    for (int w = 0; w < nw; w++) {
        uint32_t v = 0;
        for (int i = 0; i < 8; i++) {
            int at = w * 8 + i - lead;
            uint32_t pair = (at < 0 || at >= count) ? j : lv[at];
            v |= pair << (lo + 2u * (uint32_t)i);
        }
        words[w] = v;
    }
    return nw;
}

static void fs_start(uint32_t header, const uint8_t *p1, int n1, const uint8_t *p2, int n2) {
    // A token fits in 5 words, a 64 byte DATA packet in 87 at worst.
    uint32_t w1[16], w2[96];
    int c1 = n1 > 0 ? fs_pattern(w1, p1, n1, 0) : 0;
    int c2 = n2 > 0 ? fs_pattern(w2, p2, n2, 0) : 0;
    drain();
    bio_event_clear(EV_DONE);
    bio_push_fifo3((header & 0xFFFF0000u) | (uint32_t)c1 | ((uint32_t)c2 << 8));
    bio_event_set(EV_CMD);
    for (int i = 0; i < c1; i++) {
        push_wait(w1[i]);
    }
    for (int i = 0; i < c2; i++) {
        push_wait(w2[i]);
    }
    // Commands and results share FIFO 3, so wait until the core took ours
    if (c1 + c2 > 0) {
        for (int i = 0; i < 20000 && bio_fifo_level(3) > 0; i++) {
        }
    }
    s_stats.transactions++;
}

static int fs_pop(uint32_t *w) {
    for (int i = 0; i < 200; i++) {
        if (bio_fifo_level(3) > 0) {
            *w = bio_pop_fifo3();
            return 0;
        }
        bio_usbh_delay_us(10);
    }
    return -1;
}

// Get the bytes from the line samples. Returns the count, or -1.
static int fs_decode(int words, int short_last, uint8_t *out, int *loose) {
    static const int16_t at[8] = { -11, 12, 24, 36, 48, 68, 80, 92 };
    uint32_t lo = s_dp < s_dm ? s_dp : s_dm;
    uint32_t j = s_dp < s_dm ? 1u : 2u;
    uint32_t state = j;
    int32_t last_t = -72 * 6;
    int32_t phase = 0, zero_t = 0;
    int have_phase = 0, edges = 0, zeros = 0, nbits = 0, ended = 0;

    for (int w = 0; w < words && !ended; w++) {
        int take = (short_last && w == words - 1) ? 5 : 8;
        for (int i = 0; i < take && !ended; i++) {
            uint32_t s = (s_samples[w] >> (lo + 2u * (uint32_t)(take - 1 - i))) & 3u;
            int32_t t = (w == 0 && i == 0) ? 0 : (int32_t)(130 * w + at[i]) * 6;
            int32_t edge;
            int n;
            if (s == 0) {
                if (zeros == 0) {
                    zero_t = t;
                }
                if (++zeros < 2) {
                    continue;
                }
                ended = 1;
                edge = (last_t + zero_t) / 2;
            } else {
                zeros = 0;
                if (s == 3u) {
                    continue;
                }
                if (s == state) {
                    last_t = t;
                    continue;
                }
                edge = (last_t + t) / 2;
            }
            if (!have_phase) {
                if (ended) {
                    return -1;
                }
                have_phase = 1;
                phase = edge;
            } else {
                n = (int)((edge - phase + FS_T / 2) / FS_T);
                if (n < 1) {
                    n = 1;
                }
                if (nbits + n > (int)sizeof(s_bits)) {
                    return -1;
                }
                s_bits[nbits++] = 0;
                for (int b = 1; b < n; b++) {
                    s_bits[nbits++] = 1;
                }
                phase += n * FS_T;
                phase += (edge - phase) / (edges < 6 ? 2 : 4);
            }
            edges++;
            state = s;
            last_t = t;
        }
    }
    if (!ended) {
        return -1;
    }

    int p = 0;
    while (p < nbits && s_bits[p] == 0) {
        p++;
    }
    if (p < 3 || p >= nbits) {
        return -1;
    }
    p++;
    int ones = 1, got = 0, count = 0;
    uint8_t cur = 0;
    for (; p < nbits; p++) {
        if (ones == 6) {
            ones = 0;
            if (s_bits[p]) {
                return -1;
            }
            continue;
        }
        ones = s_bits[p] ? ones + 1 : 0;
        cur |= (uint8_t)(s_bits[p] << got);
        if (++got == 8) {
            if (count >= RXMAX) {
                return -1;
            }
            out[count++] = cur;
            cur = 0;
            got = 0;
        }
    }
    *loose = got;
    return count;
}

static uint32_t fs_finish(uint8_t *rx) {
    uint32_t status = 0, flags = 0;
    s_count = 0;
    if (fs_pop(&status) != 0) {
        return R_TIMEOUT;
    }
    uint32_t n = status & FS_R_COUNT;
    // Read the level once and take that many words
    uint32_t i = 0;
    while (i < n) {
        uint32_t level = bio_fifo_level(3);
        if (level == 0) {
            uint32_t w = 0;
            if (fs_pop(&w) != 0) {
                return R_BADSTART;
            }
            if (i < FS_WORDS) {
                s_samples[i] = w;
            }
            i++;
            continue;
        }
        for (; level > 0 && i < n; level--, i++) {
            uint32_t w = bio_pop_fifo3();
            if (i < FS_WORDS) {
                s_samples[i] = w;
            }
        }
    }
    // The core sets the done bit just after its last word: look often.
    for (int k = 0; k < 4000 && !(bio_event_status() & EV_DONE); k++) {
        bio_usbh_delay_us(1);
    }
    bio_event_clear(EV_DONE);
    if (status & FS_R_TIMEOUT) {
        flags |= R_TIMEOUT;
    }
    if (status & FS_R_RESET) {
        flags |= R_RESET;
    }
    if (status & FS_R_ACKED) {
        flags |= R_ACKED;
    }
    if (status & FS_R_LINE) {
        flags |= R_LINE | ((status >> 12) & 3u);
    }
    if (n > 0) {
        int loose = 0;
        int c = fs_decode((int)(n > FS_WORDS ? FS_WORDS : n), (status & FS_R_SHORT) != 0, rx, &loose);
        if (c < 0) {
            flags |= R_BADSTART;
        } else {
            s_count = c;
            if (loose) {
                flags |= R_UNALIGNED;
            }
        }
    }
    return flags;
}

static int wait_done(uint32_t limit_us);

// Gives the core the two packets it sends by itself: start of frame and ACK.
static void fs_patterns(void) {
    uint8_t rx[RXMAX];
    uint8_t sof[3], ack = PID_ACK;
    uint32_t words[20];
    token(sof, 0xA5, 0, 0);
    for (int which = 0; which < 2; which++) {
        int n = which ? fs_pattern(words, &ack, 1, 1) : fs_pattern(words, sof, 3, 1);
        drain();
        bio_event_clear(EV_DONE);
        bio_push_fifo3(FS_T_PATTERN | ((uint32_t)which << 8) | (uint32_t)n);
        bio_event_set(EV_CMD);
        for (int i = 0; i < n; i++) {
            push_wait(words[i]);
        }
        if (wait_done(5000) == 0) {
            (void)fs_finish(rx);
        }
    }
}

// Send a command to the core, words first
static void start(uint32_t header, const uint8_t *bytes, int n) {
    if (s_full) {
        fs_start(header, bytes, n, NULL, 0);
        return;
    }
    drain();
    bio_event_clear(EV_DONE);
    bio_push_fifo3(header);
    for (int i = 0; i < n; i += 4) {
        uint32_t w = 0;
        for (int j = 0; j < 4 && i + j < n; j++) {
            w |= (uint32_t)bytes[i + j] << (8 * j);
        }
        bio_push_fifo3(w);
    }
    bio_event_set(EV_CMD);
    s_stats.transactions++;
}

static int done(void) {
    if (s_full && bio_fifo_level(3) > 0) {
        return 1;
    }
    return (bio_event_status() & EV_DONE) != 0;
}

// Read the result into rx. Returns the status word.
static uint32_t finish(uint8_t *rx) {
    if (s_full) {
        return fs_finish(rx);
    }
    uint32_t status = bio_pop_fifo3();
    uint32_t n = status & 0x3Fu;
    s_count = (int)n;
    for (uint32_t i = 0; i < n; i += 4) {
        uint32_t w = bio_pop_fifo3();
        for (uint32_t j = 0; j < 4 && i + j < n && i + j < 12; j++) {
            rx[i + j] = (uint8_t)(w >> (8 * j));
        }
    }
    bio_event_clear(EV_DONE);
    return status;
}

static int wait_done(uint32_t limit_us) {
    // Full speed answers in tens of microseconds, so poll faster
    uint32_t step = s_full ? 5u : 50u;
    for (uint32_t t = 0; t < limit_us; t += step) {
        if (done()) {
            return 0;
        }
        bio_usbh_delay_us(step);
    }
    return done() ? 0 : -1;
}

// One transaction: up to two packets out, then the answer.
static int transact(const uint8_t *p1, int n1, const uint8_t *p2, int n2,
    uint32_t flags, uint8_t *rx, uint32_t *status) {
    uint8_t bytes[16];
    if (!s_running || n1 > 3 || n2 > TXMAX) {
        return BIO_USBH_E_CORE;
    }
    if (s_full) {
        fs_start(flags, p1, n1, p2, n2);
        if (wait_done(5000) != 0) {
            return BIO_USBH_E_CORE;
        }
        *status = finish(rx);
        return 0;
    }
    if (n1 + n2 > 16) {
        return BIO_USBH_E_CORE;         /* low speed carries 8 byte packets */
    }
    memcpy(bytes, p1, (size_t)n1);
    if (n2 > 0) {
        memcpy(bytes + n1, p2, (size_t)n2);
    }
    start((uint32_t)n1 | ((uint32_t)n2 << 8) | flags, bytes, n1 + n2);
    if (wait_done(5000) != 0) {
        return BIO_USBH_E_CORE;
    }
    *status = finish(rx);
    return 0;
}

// Sorts an answer that should be a handshake.
static int handshake(uint32_t status, const uint8_t *rx) {
    if (status & R_TIMEOUT) {
        s_stats.timeouts++;
        return BIO_USBH_E_TIMEOUT;
    }
    if ((status & (R_BADSTART | R_UNALIGNED)) || s_count != 1) {
        s_stats.bad_packets++;
        return BIO_USBH_E_PROTOCOL;
    }
    if (rx[0] == PID_ACK) {
        return BIO_USBH_OK;
    }
    if (rx[0] == PID_NAK) {
        s_stats.naks++;
        return BIO_USBH_NAK;
    }
    if (rx[0] == PID_STALL) {
        return BIO_USBH_E_STALL;
    }
    s_stats.bad_packets++;
    return BIO_USBH_E_PROTOCOL;
}

// Payload length of an IN, or an error. *nak is set when it had nothing.
static int in_result(uint32_t status, const uint8_t *rx, int *toggle,
    uint8_t *data, int max, int *nak) {
    uint32_t n = (uint32_t)s_count;
    *nak = 0;
    if (status & R_TIMEOUT) {
        s_stats.timeouts++;
        return BIO_USBH_E_TIMEOUT;
    }
    if ((status & (R_BADSTART | R_UNALIGNED)) || n == 0 || n > RXMAX - 2) {
        s_stats.bad_packets++;
        return BIO_USBH_E_PROTOCOL;
    }
    if (n == 1) {
        if (rx[0] == PID_NAK) {
            s_stats.naks++;
            *nak = 1;
            return 0;
        }
        if (rx[0] == PID_STALL) {
            return BIO_USBH_E_STALL;
        }
        s_stats.bad_packets++;
        return BIO_USBH_E_PROTOCOL;
    }
    if (n < 3 || (rx[0] != PID_DATA0 && rx[0] != PID_DATA1)) {
        s_stats.bad_packets++;
        return BIO_USBH_E_PROTOCOL;
    }
    int len = (int)n - 3;
    if (crc16(rx + 1, len) != (uint16_t)(rx[n - 2] | (rx[n - 1] << 8))) {
        s_stats.crc_errors++;
        return BIO_USBH_E_CRC;
    }
    if ((rx[0] == PID_DATA1) != (*toggle != 0)) {
        // The device sent the last packet again: our ACK did not reach it.
        *nak = 1;
        return 0;
    }
    *toggle ^= 1;
    if (len > max) {
        len = max;
    }
    memcpy(data, rx + 1, (size_t)len);
    return len;
}

int bio_usbh_load(uint32_t dp_pin, uint32_t dm_pin) {
    if (dp_pin > 31 || dm_pin > 31 || dp_pin == dm_pin || bio_get_fclk() == 0) {
        return -1;
    }
    if (s_full) {
        uint32_t lo = dp_pin < dm_pin ? dp_pin : dm_pin;
        uint32_t hi = dp_pin < dm_pin ? dm_pin : dp_pin;
        if (hi != lo + 1 || lo > 16) {
            return -1;
        }
        if (bio_load_code_words(BIO_USBH_CORE, usbhf_code, sizeof(usbhf_code) / sizeof(usbhf_code[0])) != 0) {
            return -1;
        }
        bio_set_divider(BIO_USBH_CORE, FS_DIV_INT, FS_DIV_FRAC);
    } else {
        if (bio_load_code_words(BIO_USBH_CORE, usbh_code, sizeof(usbh_code) / sizeof(usbh_code[0])) != 0) {
            return -1;
        }
        bio_set_divider(BIO_USBH_CORE, BIO_USBH_DIV, 0);
    }
    bio_event_clear(EV_CMD | EV_KEEPALIVE | EV_DONE);
    s_dp = dp_pin;
    s_dm = dm_pin;
    bio_map_pin(dp_pin);
    bio_map_pin(dm_pin);
    // A pull up left on either line fights the 15 k pull down.
    gpio_disable_pulls(dp_pin < 16 ? GPIO_PORT_B : GPIO_PORT_C, dp_pin & 15u);
    gpio_disable_pulls(dm_pin < 16 ? GPIO_PORT_B : GPIO_PORT_C, dm_pin & 15u);
    s_running = 0;
    return 0;
}

void bio_usbh_started(void) {
    drain();
    bio_push_fifo3(1u << s_dp);
    bio_push_fifo3(1u << s_dm);
    memset(&s_stats, 0, sizeof(s_stats));
    s_running = 1;
    if (s_full) {
        fs_patterns();
    }
}

int bio_usbh_init(uint32_t dp_pin, uint32_t dm_pin) {
    bio_stop_cores(1u << BIO_USBH_CORE);
    if (bio_usbh_load(dp_pin, dm_pin) != 0) {
        return -1;
    }
    bio_start_cores(1u << BIO_USBH_CORE);
    bio_usbh_started();
    return 0;
}

int bio_usbh_set_speed(int full) {
    uint32_t dp = s_dp, dm = s_dm;
    full = full != 0;
    if (s_running && s_full == full) {
        return 0;
    }
    bio_event_clear(EV_CMD | EV_KEEPALIVE | EV_DONE);
    bio_stop_cores(1u << BIO_USBH_CORE);
    s_running = 0;
    s_full = full;
    if (bio_usbh_load(dp, dm) != 0) {
        s_full = 0;
        return -1;
    }
    bio_start_cores(1u << BIO_USBH_CORE);
    bio_usbh_started();
    return 0;
}

int bio_usbh_speed(void) {
    return s_full;
}

// The core was stopped by someone else, with everything else on the BIO.
void bio_usbh_stopped(void) {
    s_running = 0;
}

void bio_usbh_stop(void) {
    if (!s_running) {
        return;
    }
    bio_stop_cores(1u << BIO_USBH_CORE);
    bio_event_clear(EV_CMD | EV_KEEPALIVE | EV_DONE);
    bio_unmap_pin(s_dp);
    bio_unmap_pin(s_dm);
    s_running = 0;
}

void bio_usbh_keepalive(int on) {
    if (on) {
        bio_event_set(EV_KEEPALIVE);
    } else {
        bio_event_clear(EV_KEEPALIVE);
    }
}

int bio_usbh_line_state(void) {
    uint8_t rx[RXMAX];
    if (!s_running) {
        return BIO_USBH_E_CORE;
    }
    start(T_LINE, NULL, 0);
    if (wait_done(5000) != 0) {
        return BIO_USBH_E_CORE;
    }
    uint32_t status = finish(rx);
    if (!(status & R_LINE)) {
        return BIO_USBH_E_CORE;
    }
    if ((status & 3u) == 1u) {
        return BIO_USBH_LINE_LOW;
    }
    if ((status & 3u) == 2u) {
        return BIO_USBH_LINE_FULL;
    }
    if ((status & 3u) == 3u) {
        return BIO_USBH_LINE_BOTH;
    }
    return BIO_USBH_LINE_NONE;
}

int bio_usbh_bus_reset(void) {
    uint8_t rx[RXMAX];
    if (!s_running) {
        return BIO_USBH_E_CORE;
    }
    start(T_RESET, NULL, 0);
    if (wait_done(60000) != 0) {
        return BIO_USBH_E_CORE;
    }
    return (finish(rx) & R_RESET) ? 0 : BIO_USBH_E_CORE;
}

static int setup_stage(uint8_t addr, const uint8_t setup[8]) {
    uint8_t tok[3], dat[11], rx[RXMAX];
    uint32_t status;
    token(tok, PID_SETUP, addr, 0);
    data_packet(dat, 0, setup, 8);
    int r = transact(tok, 3, dat, 11, F_EXPECT, rx, &status);
    return r != 0 ? r : handshake(status, rx);
}

// One OUT packet. Sends again on a NAK, up to naks times, and with the same
// toggle when the ACK is lost, up to tries times.
static int out_packet(uint8_t addr, uint8_t ep, int toggle, const uint8_t *d, int n,
    int naks, int tries) {
    uint8_t tok[3], dat[TXMAX], rx[RXMAX];
    uint32_t status;
    int lost = 0;
    if (n < 0 || n > 64) {
        return BIO_USBH_E_PROTOCOL;
    }
    token(tok, PID_OUT, addr, ep);
    int len = data_packet(dat, toggle, d, n);
    for (int i = 0; i < naks; i++) {
        int r = transact(tok, 3, dat, len, F_EXPECT, rx, &status);
        if (r == 0) {
            r = handshake(status, rx);
        }
        if ((r == BIO_USBH_E_TIMEOUT || r == BIO_USBH_E_PROTOCOL) && ++lost < tries) {
            s_stats.retries++;
            continue;
        }
        if (r != BIO_USBH_NAK) {
            return r;
        }
    }
    return BIO_USBH_E_TIMEOUT;
}

static int out_stage(uint8_t addr, int toggle, const uint8_t *d, int n) {
    return out_packet(addr, 0, toggle, d, n, NAK_LIMIT, 1);
}

static int in_packet(uint8_t addr, uint8_t ep, int *toggle, uint8_t *d, int max, int naks);

static int in_stage(uint8_t addr, uint8_t ep, int *toggle, uint8_t *d, int max) {
    return in_packet(addr, ep, toggle, d, max, NAK_LIMIT);
}

// One IN packet. A repeat of the last packet counts as a NAK.
static int in_packet(uint8_t addr, uint8_t ep, int *toggle, uint8_t *d, int max, int naks) {
    uint8_t tok[3], rx[RXMAX];
    uint32_t status;
    int quiet = 0;
    token(tok, PID_IN, addr, ep);
    for (int i = 0; i < naks; i++) {
        int nak;
        int r = transact(tok, 3, NULL, 0, F_EXPECT | F_AUTOACK, rx, &status);
        if (r != 0) {
            return r;
        }
        r = in_result(status, rx, toggle, d, max, &nak);
        if (r == BIO_USBH_E_TIMEOUT && ++quiet < TRIES) {
            s_stats.retries++;
            continue;
        }
        if (r < 0 || !nak) {
            return r;
        }
    }
    return BIO_USBH_E_TIMEOUT;
}

static int control_once(uint8_t addr, const uint8_t setup[8], uint8_t *data, int len) {
    int r = setup_stage(addr, setup);
    int moved = 0;
    if (r != BIO_USBH_OK) {
        return r == BIO_USBH_NAK ? BIO_USBH_E_PROTOCOL : r;
    }
    if (len > 0 && (setup[0] & 0x80)) {
        int toggle = 1;
        while (moved < len) {
            uint8_t chunk[64];
            int n = in_stage(addr, 0, &toggle, chunk, 64);
            if (n < 0) {
                return n;
            }
            int room = len - moved;
            memcpy(data + moved, chunk, (size_t)(n < room ? n : room));
            moved += n < room ? n : room;
            if (n < s_mps) {
                break;
            }
        }
        r = out_stage(addr, 1, NULL, 0);
        return r == BIO_USBH_OK ? moved : r;
    }
    if (len > 0) {
        int toggle = 1;
        while (moved < len) {
            int n = len - moved > 8 ? 8 : len - moved;
            r = out_stage(addr, toggle, data + moved, n);
            if (r != BIO_USBH_OK) {
                return r;
            }
            toggle ^= 1;
            moved += n;
        }
    }
    int toggle = 1;
    uint8_t none[64];
    r = in_stage(addr, 0, &toggle, none, 64);
    return r < 0 ? r : moved;
}

int bio_usbh_control(uint8_t addr, const uint8_t setup[8], uint8_t *data, int len) {
    int r = BIO_USBH_E_CORE;
    for (int i = 0; i < TRIES; i++) {
        r = control_once(addr, setup, data, len);
        if (r >= 0 || r == BIO_USBH_E_STALL || r == BIO_USBH_E_CORE) {
            return r;
        }
        s_stats.retries++;
    }
    return r;
}

int bio_usbh_in_start(uint8_t addr, uint8_t ep) {
    uint8_t tok[3];
    if (!s_running) {
        return BIO_USBH_E_CORE;
    }
    token(tok, PID_IN, addr, ep);
    if (s_full) {
        fs_start(F_EXPECT | F_AUTOACK, tok, 3, NULL, 0);
    } else {
        start(3u | F_EXPECT | F_AUTOACK, tok, 3);
    }
    return 0;
}

int bio_usbh_in_ready(void) {
    return done();
}

int bio_usbh_in_finish(int *toggle, uint8_t *data, int max, int *nak) {
    uint8_t rx[RXMAX];
    uint32_t status = finish(rx);
    return in_result(status, rx, toggle, data, max, nak);
}

int bio_usbh_interrupt_in(uint8_t addr, uint8_t ep, int *toggle, uint8_t *data, int max, int *nak) {
    int r = bio_usbh_in_start(addr, ep);
    if (r != 0) {
        return r;
    }
    if (wait_done(5000) != 0) {
        return BIO_USBH_E_CORE;
    }
    return bio_usbh_in_finish(toggle, data, max, nak);
}

static void make_setup(uint8_t *s, uint8_t type, uint8_t request, uint16_t value, uint16_t index, uint16_t length) {
    s[0] = type;
    s[1] = request;
    s[2] = (uint8_t)value;
    s[3] = (uint8_t)(value >> 8);
    s[4] = (uint8_t)index;
    s[5] = (uint8_t)(index >> 8);
    s[6] = (uint8_t)length;
    s[7] = (uint8_t)(length >> 8);
}

// Find a boot keyboard or mouse and its interrupt endpoint
static int find_hid(const uint8_t *cfg, int total, bio_usbh_kbd_t *k, int protocol) {
    int at = 0;
    int in_hid = 0;
    while (at + 2 <= total && cfg[at] >= 2 && at + cfg[at] <= total) {
        const uint8_t *d = cfg + at;
        if (d[1] == 4 && d[0] >= 9) {
            in_hid = d[5] == 3 && d[6] == 1 && d[7] == protocol;
            if (in_hid) {
                k->interface = d[2];
            }
        } else if (d[1] == 5 && d[0] >= 7 && in_hid) {
            if ((d[2] & 0x80) && (d[3] & 3) == 3) {
                k->ep = d[2] & 0x0F;
                k->interval = d[6];
                return 0;
            }
        }
        at += d[0];
    }
    return -1;
}

static int hid_attach(bio_usbh_kbd_t *k, int protocol);

int bio_usbh_kbd_attach(bio_usbh_kbd_t *k) {
    return hid_attach(k, 1);
}

int bio_usbh_mouse_attach(bio_usbh_kbd_t *k) {
    return hid_attach(k, 2);
}

// Reset, read the descriptors and set address 1.
// Returns the configuration length.
static int enumerate(uint8_t *cfg, int room, uint16_t *vid, uint16_t *pid) {
    uint8_t s[8], dev[18];
    int r;

    bio_usbh_keepalive(0);
    bio_usbh_delay_us(2000);
    r = bio_usbh_line_state();
    if (r < 0) {
        return r;
    }
    if (r != BIO_USBH_LINE_LOW && r != BIO_USBH_LINE_FULL) {
        return BIO_USBH_E_NODEVICE;
    }
    if ((r == BIO_USBH_LINE_FULL) != (s_full != 0)) {
        if (bio_usbh_set_speed(r == BIO_USBH_LINE_FULL) != 0) {
            return BIO_USBH_E_NODEVICE;
        }
    }
    s_mps = 8;
    bio_usbh_delay_us(100000);          /* let the device's supply settle */
    r = bio_usbh_bus_reset();
    if (r != 0) {
        return r;
    }
    bio_usbh_keepalive(1);
    bio_usbh_delay_us(20000);           /* reset recovery */

    make_setup(s, 0x80, 6, 0x0100, 0, 8);
    r = bio_usbh_control(0, s, dev, 8);
    if (r < 8) {
        return r < 0 ? r : BIO_USBH_E_PROTOCOL;
    }
    if (dev[7] != 8 && dev[7] != 16 && dev[7] != 32 && dev[7] != 64) {
        return BIO_USBH_E_PROTOCOL;
    }
    s_mps = dev[7];

    make_setup(s, 0x00, 5, 1, 0, 0);
    r = bio_usbh_control(0, s, NULL, 0);
    if (r < 0) {
        return r;
    }
    bio_usbh_delay_us(5000);

    make_setup(s, 0x80, 6, 0x0100, 0, 18);
    r = bio_usbh_control(1, s, dev, 18);
    if (r < 18) {
        return r < 0 ? r : BIO_USBH_E_PROTOCOL;
    }
    *vid = (uint16_t)(dev[8] | (dev[9] << 8));
    *pid = (uint16_t)(dev[10] | (dev[11] << 8));

    make_setup(s, 0x80, 6, 0x0200, 0, 9);
    r = bio_usbh_control(1, s, cfg, 9);
    if (r < 9) {
        return r < 0 ? r : BIO_USBH_E_PROTOCOL;
    }
    int total = cfg[2] | (cfg[3] << 8);
    if (total > room) {
        total = room;
    }
    make_setup(s, 0x80, 6, 0x0200, 0, (uint16_t)total);
    r = bio_usbh_control(1, s, cfg, total);
    if (r < 9) {
        return r < 0 ? r : BIO_USBH_E_PROTOCOL;
    }
    return r;
}

static uint8_t s_cfg[256];

static int set_config(uint8_t addr, uint8_t config) {
    uint8_t s[8];
    make_setup(s, 0x00, 9, config, 0, 0);
    int r = bio_usbh_control(addr, s, NULL, 0);
    return r < 0 ? r : 0;
}

// After SET_CONFIGURATION: boot protocol and reports on change only.
static int hid_start(bio_usbh_kbd_t *k) {
    uint8_t s[8];
    int r;

    make_setup(s, 0x21, 0x0B, 0, k->interface, 0);     /* boot protocol */
    r = bio_usbh_control(k->addr, s, NULL, 0);
    if (r < 0 && r != BIO_USBH_E_STALL) {
        return r;
    }
    make_setup(s, 0x21, 0x0A, 0, k->interface, 0);     /* report on change only */
    r = bio_usbh_control(k->addr, s, NULL, 0);
    if (r < 0 && r != BIO_USBH_E_STALL) {
        return r;
    }
    k->toggle = 0;
    return 0;
}

static int hid_attach(bio_usbh_kbd_t *k, int protocol) {
    int r;

    memset(k, 0, sizeof(*k));
    r = enumerate(s_cfg, (int)sizeof(s_cfg), &k->vid, &k->pid);
    if (r < 0) {
        return r;
    }
    k->addr = 1;
    k->config = s_cfg[5];
    if (find_hid(s_cfg, r, k, protocol) != 0) {
        return BIO_USBH_E_PROTOCOL;
    }
    r = set_config(k->addr, k->config);
    if (r < 0) {
        return r;
    }
    return hid_start(k);
}

int bio_usbh_kbd_set_leds(bio_usbh_kbd_t *k, uint8_t leds) {
    uint8_t s[8];
    make_setup(s, 0x21, 0x09, 0x0200, k->interface, 1);
    return bio_usbh_control(k->addr, s, &leds, 1);
}

const bio_usbh_stats_t *bio_usbh_stats(void) {
    return &s_stats;
}

// bulk endpoints

int bio_usbh_bulk_in(uint8_t addr, uint8_t ep, int *toggle, uint8_t *data, int max) {
    if (!s_running) {
        return BIO_USBH_E_CORE;
    }
    return in_packet(addr, ep & 0x0F, toggle, data, max, BULK_NAK_LIMIT);
}

int bio_usbh_bulk_out(uint8_t addr, uint8_t ep, int *toggle, const uint8_t *data, int n) {
    if (!s_running) {
        return BIO_USBH_E_CORE;
    }
    int r = out_packet(addr, ep & 0x0F, *toggle, data, n, BULK_NAK_LIMIT, TRIES);
    if (r == BIO_USBH_OK) {
        *toggle ^= 1;
    }
    return r;
}

int bio_usbh_clear_halt(uint8_t addr, uint8_t ep_address) {
    uint8_t s[8];
    make_setup(s, 0x02, 0x01, 0, ep_address, 0);        /* CLEAR_FEATURE(ENDPOINT_HALT) */
    int r = bio_usbh_control(addr, s, NULL, 0);
    return r < 0 ? r : 0;
}

// mass storage: Bulk Only Transport and SCSI

#define CBW_SIG         0x43425355u
#define CSW_SIG         0x53425355u
#define MSC_BLOCKS_PER_CMD  64u

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint32_t get_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint32_t get_le32(const uint8_t *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int msc_clear_in(bio_usbh_msc_t *m) {
    m->toggle_in = 0;
    return bio_usbh_clear_halt(m->addr, (uint8_t)(0x80 | m->ep_in));
}

static int msc_clear_out(bio_usbh_msc_t *m) {
    m->toggle_out = 0;
    return bio_usbh_clear_halt(m->addr, m->ep_out);
}

// Reset recovery, BOT 5.3.4. Both toggles go back to DATA0.
int bio_usbh_msc_reset(bio_usbh_msc_t *m) {
    uint8_t s[8];
    m->resets++;
    make_setup(s, 0x21, 0xFF, 0, m->interface, 0);
    int r = bio_usbh_control(m->addr, s, NULL, 0);
    if (r < 0) {
        return r;
    }
    r = msc_clear_in(m);
    if (r < 0) {
        return r;
    }
    return msc_clear_out(m);
}

// Read data packets until len bytes or a short one
static int msc_data_in(bio_usbh_msc_t *m, uint8_t *buf, uint32_t len, uint32_t *got) {
    uint8_t chunk[64];
    while (*got < len) {
        uint32_t room = len - *got;
        uint8_t *to = room >= m->mps_in ? buf + *got : chunk;
        int n = in_packet(m->addr, m->ep_in, &m->toggle_in, to, m->mps_in, BULK_NAK_LIMIT);
        if (n < 0) {
            return n;
        }
        if ((uint32_t)n > room) {
            return BIO_USBH_E_PROTOCOL;     /* more than the CBW asked for */
        }
        if (to == chunk) {
            memcpy(buf + *got, chunk, (size_t)n);
        }
        *got += (uint32_t)n;
        if (n < m->mps_in) {
            break;
        }
    }
    return 0;
}

static int msc_data_out(bio_usbh_msc_t *m, const uint8_t *buf, uint32_t len, uint32_t *sent) {
    while (*sent < len) {
        uint32_t n = len - *sent > m->mps_out ? m->mps_out : len - *sent;
        int r = bio_usbh_bulk_out(m->addr, m->ep_out, &m->toggle_out, buf + *sent, (int)n);
        if (r != BIO_USBH_OK) {
            return r;
        }
        *sent += n;
    }
    return 0;
}

// Read the CSW, once more after a STALL (BOT 6.7.2)
static int msc_status(bio_usbh_msc_t *m, uint8_t csw[13]) {
    for (int i = 0; i < 2; i++) {
        int n = in_packet(m->addr, m->ep_in, &m->toggle_in, csw, 13, BULK_NAK_LIMIT);
        if (n == BIO_USBH_E_STALL && i == 0) {
            m->stalls++;
            if (msc_clear_in(m) < 0) {
                return BIO_USBH_E_PROTOCOL;
            }
            continue;
        }
        if (n < 0) {
            return n;
        }
        return n == 13 ? 0 : BIO_USBH_E_PROTOCOL;
    }
    return BIO_USBH_E_STALL;
}

// One command, its data and its status.
// Returns 0, BIO_USBH_E_CHECK if the device refused it, or an error.
static int msc_once(bio_usbh_msc_t *m, const uint8_t *cb, int cblen, int dir_in,
    uint8_t *data, uint32_t len) {
    uint8_t cbw[31], csw[13];
    uint32_t moved = 0;
    int r;

    memset(cbw, 0, sizeof(cbw));
    m->tag++;
    put_le32(cbw, CBW_SIG);
    put_le32(cbw + 4, m->tag);
    put_le32(cbw + 8, len);
    cbw[12] = dir_in ? 0x80 : 0x00;
    cbw[13] = 0;                        /* LUN */
    cbw[14] = (uint8_t)cblen;
    memcpy(cbw + 15, cb, (size_t)cblen);
    r = bio_usbh_bulk_out(m->addr, m->ep_out, &m->toggle_out, cbw, 31);
    if (r != BIO_USBH_OK) {
        goto recover;
    }
    if (len > 0) {
        r = dir_in ? msc_data_in(m, data, len, &moved) : msc_data_out(m, data, len, &moved);
        if (r == BIO_USBH_E_STALL) {
            // The device ended the data stage early; the CSW says why.
            m->stalls++;
            r = dir_in ? msc_clear_in(m) : msc_clear_out(m);
            if (r < 0) {
                goto recover;
            }
        } else if (r != 0) {
            goto recover;
        }
    }
    r = msc_status(m, csw);
    if (r != 0) {
        goto recover;
    }
    if (get_le32(csw) != CSW_SIG || get_le32(csw + 4) != m->tag || csw[12] > 1) {
        r = BIO_USBH_E_PROTOCOL;        /* not valid or a phase error */
        goto recover;
    }
    m->residue = get_le32(csw + 8);
    if (csw[12] == 1) {
        return BIO_USBH_E_CHECK;
    }
    // Some drives send less and report no residue
    if (moved < len && m->residue < len - moved) {
        m->residue = len - moved;
    }
    return 0;

recover:
    (void)bio_usbh_msc_reset(m);
    return r == 0 ? BIO_USBH_E_PROTOCOL : r;
}

int bio_usbh_msc_command(bio_usbh_msc_t *m, const uint8_t *cb, int cblen, int dir_in,
    void *data, uint32_t len) {
    int r = BIO_USBH_E_PROTOCOL;
    if (cblen < 1 || cblen > 16) {
        return BIO_USBH_E_PROTOCOL;
    }
    for (int i = 0; i < TRIES; i++) {
        r = msc_once(m, cb, cblen, dir_in, (uint8_t *)data, len);
        if (r == 0 || r == BIO_USBH_E_CHECK || r == BIO_USBH_E_CORE) {
            return r;
        }
        m->retries++;
    }
    return r;
}

int bio_usbh_msc_request_sense(bio_usbh_msc_t *m) {
    uint8_t cb[6] = { 0x03, 0, 0, 0, 18, 0 };
    uint8_t d[18];
    memset(d, 0, sizeof(d));
    int r = bio_usbh_msc_command(m, cb, 6, 1, d, 18);
    if (r == 0) {
        m->sense_key = d[2] & 0x0F;
        m->asc = d[12];
        m->ascq = d[13];
    }
    return r;
}

// A command that failed: read the sense data, keep BIO_USBH_E_CHECK.
static int msc_checked(bio_usbh_msc_t *m, const uint8_t *cb, int cblen, int dir_in,
    void *data, uint32_t len) {
    int r = bio_usbh_msc_command(m, cb, cblen, dir_in, data, len);
    if (r == BIO_USBH_E_CHECK) {
        (void)bio_usbh_msc_request_sense(m);
    }
    return r;
}

int bio_usbh_msc_test_unit_ready(bio_usbh_msc_t *m) {
    uint8_t cb[6] = { 0x00, 0, 0, 0, 0, 0 };
    return msc_checked(m, cb, 6, 0, NULL, 0);
}

static void copy_trim(char *to, const uint8_t *from, int n) {
    memcpy(to, from, (size_t)n);
    to[n] = 0;
    for (int i = n - 1; i >= 0 && (to[i] == ' ' || to[i] == 0); i--) {
        to[i] = 0;
    }
    for (int i = 0; i < n && to[i]; i++) {
        if (to[i] < 0x20 || to[i] > 0x7E) {
            to[i] = '?';
        }
    }
}

int bio_usbh_msc_inquiry(bio_usbh_msc_t *m) {
    uint8_t cb[6] = { 0x12, 0, 0, 0, 36, 0 };
    uint8_t d[36];
    memset(d, 0, sizeof(d));
    int r = msc_checked(m, cb, 6, 1, d, 36);
    if (r == 0) {
        m->device_type = d[0] & 0x1F;
        m->removable = (d[1] & 0x80) != 0;
        copy_trim(m->vendor, d + 8, 8);
        copy_trim(m->product, d + 16, 16);
        copy_trim(m->revision, d + 32, 4);
    }
    return r;
}

int bio_usbh_msc_read_capacity(bio_usbh_msc_t *m) {
    uint8_t cb[10] = { 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint8_t d[8];
    int r = msc_checked(m, cb, 10, 1, d, 8);
    if (r == 0) {
        m->blocks = get_be32(d) + 1u;
        m->block_size = get_be32(d + 4);
        if (m->block_size == 0 || m->block_size > 4096) {
            return BIO_USBH_E_PROTOCOL;
        }
    }
    return r;
}

static int msc_rw(bio_usbh_msc_t *m, uint8_t op, uint32_t lba, uint32_t count, uint8_t *buf) {
    if (m->block_size == 0) {
        return BIO_USBH_E_NODEVICE;
    }
    while (count > 0) {
        uint32_t n = count > MSC_BLOCKS_PER_CMD ? MSC_BLOCKS_PER_CMD : count;
        uint8_t cb[10] = { op, 0, 0, 0, 0, 0, 0, (uint8_t)(n >> 8), (uint8_t)n, 0 };
        put_be32(cb + 2, lba);
        int r = msc_checked(m, cb, 10, op == 0x28, buf, n * m->block_size);
        if (r != 0) {
            return r;
        }
        if (m->residue != 0) {
            return BIO_USBH_E_PROTOCOL;     /* the drive moved fewer blocks */
        }
        lba += n;
        count -= n;
        buf += n * m->block_size;
    }
    return 0;
}

int bio_usbh_msc_read(bio_usbh_msc_t *m, uint32_t lba, uint32_t count, void *buf) {
    return msc_rw(m, 0x28, lba, count, (uint8_t *)buf);
}

int bio_usbh_msc_write(bio_usbh_msc_t *m, uint32_t lba, uint32_t count, const void *buf) {
    return msc_rw(m, 0x2A, lba, count, (uint8_t *)(uintptr_t)buf);
}

uint32_t bio_usbh_msc_block_count(const bio_usbh_msc_t *m) {
    return m->blocks;
}

uint32_t bio_usbh_msc_block_size(const bio_usbh_msc_t *m) {
    return m->block_size;
}

// Find the mass storage interface and its two bulk endpoints
static int find_msc(const uint8_t *cfg, int total, bio_usbh_msc_t *m) {
    int at = 0, in_msc = 0;
    while (at + 2 <= total && cfg[at] >= 2 && at + cfg[at] <= total) {
        const uint8_t *d = cfg + at;
        if (d[1] == 4 && d[0] >= 9) {
            if (m->ep_in && m->ep_out) {
                return 0;
            }
            in_msc = d[5] == 8 && d[6] == 6 && d[7] == 0x50;
            m->ep_in = m->ep_out = 0;
            if (in_msc) {
                m->interface = d[2];
            }
        } else if (d[1] == 5 && d[0] >= 7 && in_msc && (d[3] & 3) == 2) {
            uint16_t mps = (uint16_t)((d[4] | (d[5] << 8)) & 0x7FF);
            if (d[2] & 0x80) {
                m->ep_in = d[2] & 0x0F;
                m->mps_in = mps;
            } else {
                m->ep_out = d[2] & 0x0F;
                m->mps_out = mps;
            }
        }
        at += d[0];
    }
    return m->ep_in && m->ep_out ? 0 : -1;
}

// Looks for the interface in a configuration descriptor of total bytes.
static int msc_find(bio_usbh_msc_t *m, int total) {
    if (!s_full || find_msc(s_cfg, total, m) != 0) {
        return BIO_USBH_E_PROTOCOL;     /* bulk needs full speed */
    }
    if (m->mps_in < 8 || m->mps_in > 64 || m->mps_out < 8 || m->mps_out > 64) {
        return BIO_USBH_E_PROTOCOL;
    }
    return 0;
}

// After SET_CONFIGURATION: INQUIRY, wait until ready, READ CAPACITY.
static int msc_start(bio_usbh_msc_t *m) {
    uint8_t s[8], lun = 0;
    int r;

    // Get Max LUN (BOT 3.2); a device with one LUN may STALL it.
    make_setup(s, 0xA1, 0xFE, 0, m->interface, 1);
    r = bio_usbh_control(m->addr, s, &lun, 1);
    m->max_lun = r == 1 ? lun : 0;

    r = bio_usbh_msc_inquiry(m);
    if (r != 0) {
        return r;
    }
    // Drives answer UNIT ATTENTION or NOT READY at first, so keep asking
    for (int i = 0; ; i++) {
        r = bio_usbh_msc_test_unit_ready(m);
        if (r == 0) {
            break;
        }
        if (r != BIO_USBH_E_CHECK || i >= 50) {
            return r;
        }
        bio_usbh_delay_us(10000);
    }
    return bio_usbh_msc_read_capacity(m);
}

int bio_usbh_msc_attach(bio_usbh_msc_t *m) {
    int r;

    memset(m, 0, sizeof(*m));
    r = enumerate(s_cfg, (int)sizeof(s_cfg), &m->vid, &m->pid);
    if (r < 0) {
        return r;
    }
    m->addr = 1;
    m->config = s_cfg[5];
    r = msc_find(m, r);
    if (r != 0) {
        return r;
    }
    r = set_config(m->addr, m->config);
    if (r < 0) {
        return r;
    }
    return msc_start(m);
}

// Enumerates once and starts every interface this driver knows.
int bio_usbh_attach(bio_usbh_device_t *d) {
    int total, r;

    memset(d, 0, sizeof(*d));
    total = enumerate(s_cfg, (int)sizeof(s_cfg), &d->vid, &d->pid);
    if (total < 0) {
        return total;
    }
    d->full_speed = (uint8_t)(s_full != 0);
    d->interfaces = s_cfg[4];
    for (int at = 0; at + 2 <= total && s_cfg[at] >= 2; at += s_cfg[at]) {
        if (s_cfg[at + 1] == 4 && s_cfg[at] >= 9) {
            d->if_class = s_cfg[at + 5];
            d->if_subclass = s_cfg[at + 6];
            d->if_protocol = s_cfg[at + 7];
            break;
        }
    }

    if (find_hid(s_cfg, total, &d->kbd, 1) == 0) {
        d->types |= BIO_USBH_DEV_KEYBOARD;
    }
    if (find_hid(s_cfg, total, &d->mouse, 2) == 0) {
        d->types |= BIO_USBH_DEV_MOUSE;
    }
    if (msc_find(&d->drive, total) == 0) {
        d->types |= BIO_USBH_DEV_DRIVE;
    }

    r = set_config(1, s_cfg[5]);
    if (r < 0) {
        return r;
    }
    if (d->types & BIO_USBH_DEV_KEYBOARD) {
        d->kbd.addr = 1;
        d->kbd.config = s_cfg[5];
        d->kbd.vid = d->vid;
        d->kbd.pid = d->pid;
        r = hid_start(&d->kbd);
        if (r < 0) {
            return r;
        }
    }
    if (d->types & BIO_USBH_DEV_MOUSE) {
        d->mouse.addr = 1;
        d->mouse.config = s_cfg[5];
        d->mouse.vid = d->vid;
        d->mouse.pid = d->pid;
        r = hid_start(&d->mouse);
        if (r < 0) {
            return r;
        }
    }
    if (d->types & BIO_USBH_DEV_DRIVE) {
        d->drive.addr = 1;
        d->drive.config = s_cfg[5];
        d->drive.vid = d->vid;
        d->drive.pid = d->pid;
        r = msc_start(&d->drive);
        if (r < 0) {
            return r;
        }
    }
    return d->types;
}
