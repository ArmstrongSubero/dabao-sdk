/*
 * vr_vad.c
 * Voice activity detection
 *
 * License: Apache 2.0
 */

#include "voicercg.h"
#include <string.h>

#define VAD_FRAME 240

void vr_estimate_noise(const uint16_t *samples, uint16_t count,
                       vr_vad_params *out)
{
    uint32_t sum = 0;
    uint32_t energy_sum = 0;
    uint16_t zcross = 0;
    uint16_t frames, i, f;
    int prev_sign, cur_sign;
    int32_t centered;

    memset(out, 0, sizeof(*out));
    if (count == 0) return;

    for (i = 0; i < count; i++)
        sum += samples[i];
    out->noise = (uint16_t)(sum / count);

    frames = count / VAD_FRAME;
    if (frames == 0) frames = 1;

    for (f = 0; f < frames; f++) {
        uint32_t fe = 0;
        uint16_t fz = 0;
        prev_sign = 0;

        for (i = 0; i < VAD_FRAME && (f * VAD_FRAME + i) < count; i++) {
            uint16_t idx = f * VAD_FRAME + i;
            centered = (int32_t)samples[idx] - (int32_t)out->noise;
            fe += (uint32_t)(centered * centered) >> 8;
            cur_sign = (centered >= 0) ? 1 : 0;
            if (i > 0 && cur_sign != prev_sign) fz++;
            prev_sign = cur_sign;
        }

        energy_sum += fe / VAD_FRAME;
        zcross += fz;
    }

    out->average = energy_sum / frames;
    out->energy = (uint32_t)(out->average * VR_ENERGY_RATE);
    out->zerocross = (uint16_t)(zcross / frames +
                     (uint16_t)(zcross * VR_ZEROCROSS_RATE));
}

void vr_detect_speech(const uint16_t *samples, uint16_t count,
                      const vr_vad_params *vad, vr_speech_seg *out)
{
    uint16_t total_frames, f, i;
    int start_frame = -1, end_frame = -1;
    int32_t centered;

    out->start = NULL;
    out->end = NULL;

    if (count < VAD_FRAME) return;
    total_frames = count / VAD_FRAME;

    for (f = 0; f < total_frames; f++) {
        uint32_t fe = 0;
        const uint16_t *frame = samples + f * VAD_FRAME;

        for (i = 0; i < VAD_FRAME; i++) {
            centered = (int32_t)frame[i] - (int32_t)vad->noise;
            fe += (uint32_t)(centered * centered) >> 8;
        }
        fe /= VAD_FRAME;

        if (fe > vad->energy) {
            if (start_frame < 0) start_frame = f;
            end_frame = f;
        }
    }

    if (start_frame < 0) return;

    while (start_frame > 0) {
        uint16_t zc = 0;
        int prev = 0, cur;
        const uint16_t *frame = samples + (start_frame - 1) * VAD_FRAME;

        for (i = 0; i < VAD_FRAME; i++) {
            centered = (int32_t)frame[i] - (int32_t)vad->noise;
            cur = (centered >= 0) ? 1 : 0;
            if (i > 0 && cur != prev) zc++;
            prev = cur;
        }
        if (zc > vad->zerocross) start_frame--;
        else break;
    }

    while (end_frame < (int)total_frames - 1) {
        uint16_t zc = 0;
        int prev = 0, cur;
        const uint16_t *frame = samples + (end_frame + 1) * VAD_FRAME;

        for (i = 0; i < VAD_FRAME; i++) {
            centered = (int32_t)frame[i] - (int32_t)vad->noise;
            cur = (centered >= 0) ? 1 : 0;
            if (i > 0 && cur != prev) zc++;
            prev = cur;
        }
        if (zc > vad->zerocross) end_frame++;
        else break;
    }

    out->start = samples + start_frame * VAD_FRAME;
    out->end   = samples + (end_frame + 1) * VAD_FRAME;
    if (out->end > samples + count)
        out->end = samples + count;
}
