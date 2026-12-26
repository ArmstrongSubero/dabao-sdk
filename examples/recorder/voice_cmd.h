/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Spoken command listener for the recorder
 * Takes 10 bit ADC samples at 8 kHz and matches words with MFCC and DTW.
 * A word is 0.15 to 1.5 seconds of sound with quiet on both sides.
 */

#ifndef VOICE_CMD_H
#define VOICE_CMD_H

#include <stdint.h>
#include "voicercg/voicercg.h"

#define VC_WORDS        12u
#define VC_NONE         0xFFu
#define VC_FRAME        240u
#define VC_PRE_FRAMES   6u
#define VC_START_FRAMES 2u
#define VC_HANG_FRAMES  12u
#define VC_TAIL_FRAMES  1u
#define VC_LEAD         ((VC_PRE_FRAMES - VC_START_FRAMES - 1u) * VC_FRAME)
#define VC_MIN_FRAMES   5u
#define VC_SEG_MAX      12000u
#define VC_GIVE_UP      24000u
#define VC_FLOOR        400u
#define VC_NOISE_RATE   9u
#define VC_LEVEL        12000
#define VC_STORE_MAGIC  0x31545642u

/* Distance limits, stricter for unlock and enrolment */
#ifndef VC_THRESHOLD
#define VC_THRESHOLD    64u
#endif
#define VC_STRICT       48u
#define VC_TAKES_AGREE  52u
#define VC_TWIN_LIMIT   52u

typedef struct {
    uint32_t magic;
    uint32_t have;
    vr_features word[VC_WORDS];
} vc_store_t;

static vc_store_t vc_store;
static vr_features vc_input;
static vr_features vc_first;
static vr_scratch vc_scratch;

static uint16_t vc_seg[VC_SEG_MAX];
static uint16_t vc_pre[VC_PRE_FRAMES * VC_FRAME];
static uint16_t vc_frame[VC_FRAME];

static struct {
    int32_t dc;
    uint32_t primed;
    uint32_t fill;
    uint32_t energy;
    int32_t sum;
    uint32_t noise;
    uint32_t pre_at;
    uint32_t run;
    uint32_t active;
    uint32_t quiet;
    uint32_t len;
    uint32_t total;
    uint32_t lowest;
} vc;

static uint32_t vc_dist[VC_WORDS];

static void vc_reset(void)
{
    uint32_t i;

    for (i = 0; i < VC_PRE_FRAMES * VC_FRAME; i++) {
        vc_pre[i] = 32768u;
    }
    vc.pre_at = 0;
    vc.fill = 0;
    vc.energy = 0;
    vc.sum = 0;
    vc.run = 0;
    vc.active = 0;
    vc.quiet = 0;
    vc.len = 0;
}

static void vc_start(void)
{
    uint32_t f, i, from;

    for (f = 0; f < VC_PRE_FRAMES; f++) {
        from = ((vc.pre_at + f) % VC_PRE_FRAMES) * VC_FRAME;
        for (i = 0; i < VC_FRAME; i++) {
            vc_seg[f * VC_FRAME + i] = vc_pre[from + i];
        }
    }
    vc.len = VC_PRE_FRAMES * VC_FRAME;
    vc.total = vc.len;
    vc.active = 1;
    vc.quiet = 0;
    vc.lowest = 0xFFFFFFFFu;
}

static int vc_frame_done(void)
{
    int32_t mean = vc.sum / (int32_t)VC_FRAME;
    uint32_t fe = vc.energy / VC_FRAME;
    uint32_t off = (uint32_t)(mean * mean) >> 8;
    uint32_t limit = vc.noise * VC_NOISE_RATE;
    uint32_t loud, i;

    fe = fe > off ? fe - off : 0u;
    vc.fill = 0;
    vc.energy = 0;
    vc.sum = 0;
    if (limit < VC_FLOOR) {
        limit = VC_FLOOR;
    }
    loud = fe > limit;

    if (!vc.active) {
        for (i = 0; i < VC_FRAME; i++) {
            vc_pre[vc.pre_at * VC_FRAME + i] = vc_frame[i];
        }
        vc.pre_at = (vc.pre_at + 1u) % VC_PRE_FRAMES;

        if (loud) {
            vc.run++;
        } else {
            vc.run = 0;
            vc.noise = (vc.noise * 15u + fe) / 16u;
        }
        if (vc.run >= VC_START_FRAMES) {
            vc_start();
        }
        return 0;
    }

    vc.total += VC_FRAME;
    if (vc.len + VC_FRAME <= VC_SEG_MAX) {
        for (i = 0; i < VC_FRAME; i++) {
            vc_seg[vc.len + i] = vc_frame[i];
        }
        vc.len += VC_FRAME;
    }
    if (fe < vc.lowest) {
        vc.lowest = fe;
    }
    if (vc.total >= VC_GIVE_UP) {
        vc.noise = vc.lowest;
        vc_reset();
        return 0;
    }

    vc.quiet = loud ? 0u : vc.quiet + 1u;
    if (vc.quiet < VC_HANG_FRAMES) {
        return 0;
    }

    vc.active = 0;
    vc.run = 0;
    if (vc.total > VC_SEG_MAX) {
        return 0;
    }
    vc.len -= (VC_HANG_FRAMES - VC_TAIL_FRAMES) * VC_FRAME;
    if (vc.len < (VC_PRE_FRAMES + VC_MIN_FRAMES) * VC_FRAME) {
        return 0;
    }
    return 1;
}

/* One sample in. Returns 1 when a whole word is waiting in vc_seg. */
static int vc_feed(uint32_t raw)
{
    int32_t c;

    if (!vc.primed) {
        vc.dc = (int32_t)(raw << 8);
        vc.primed = 1;
    }
    vc.dc += ((int32_t)(raw << 8) - vc.dc) >> 10;

    c = ((int32_t)raw - (vc.dc >> 8)) * 64;
    if (c > 32767) {
        c = 32767;
    }
    if (c < -32767) {
        c = -32767;
    }
    vc_frame[vc.fill++] = (uint16_t)(32768 + c);
    vc.energy += (uint32_t)(c * c) >> 8;
    vc.sum += c;

    if (vc.fill < VC_FRAME) {
        return 0;
    }
    return vc_frame_done();
}

/* Turns the waiting word into features in vc_input. 0 when it worked. */
static int vc_measure(void)
{
    vr_speech_seg seg;
    int32_t peak = 1, c;
    uint32_t i;

    for (i = 0; i < vc.len; i++) {
        c = (int32_t)vc_seg[i] - 32768;
        if (c < 0) {
            c = -c;
        }
        if (c > peak) {
            peak = c;
        }
    }
    for (i = 0; i < vc.len; i++) {
        c = (int32_t)vc_seg[i] - 32768;
        vc_seg[i] = (uint16_t)(32768 + c * VC_LEVEL / peak);
    }

    seg.start = vc_seg;
    seg.end = vc_seg + vc.len;
    vr_extract_features_floor(&seg, (int)VC_LEAD, &vc_scratch, &vc_input);
    return vc_input.frame_count == 0u ? -1 : 0;
}

/* Matches vc_input. Returns the word number or VC_NONE. */
static uint32_t vc_match(uint32_t *dist)
{
    uint32_t best = VR_ERR_NO_MATCH, second = VR_ERR_NO_MATCH;
    uint32_t word = VC_NONE, i, d;

    for (i = 0; i < VC_WORDS; i++) {
        vc_dist[i] = VR_ERR_NO_MATCH;
        if (!(vc_store.have & (1u << i))) {
            continue;
        }
        d = vr_match(&vc_input, &vc_store.word[i]);
        vc_dist[i] = d;
        if (d < best) {
            second = best;
            best = d;
            word = i;
        } else if (d < second) {
            second = d;
        }
    }
    if (dist) {
        *dist = best;
    }
    if (best > VC_THRESHOLD) {
        return VC_NONE;
    }
    if (second != VR_ERR_NO_MATCH && best * 4u > second * 3u) {
        return VC_NONE;
    }
    return word;
}

/* Enrolment: the first take is kept, the second is averaged into it. */
static void vc_enrol(uint32_t word, uint32_t take)
{
    if (take == 0u) {
        vc_first = vc_input;
        return;
    }
    vr_average_features(&vc_first, &vc_input, &vc_store.word[word]);
    vc_store.have |= 1u << word;
    vc_store.magic = VC_STORE_MAGIC;
}

#endif
