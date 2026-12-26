/*
 * vr_pipeline.c
 * Train, average and recognize
 *
 * License: Apache 2.0
 */

#include "voicercg.h"
#include <string.h>

int vr_train(const uint16_t *samples, uint16_t sample_count,
             uint16_t noise_count,
             vr_scratch *scratch,
             vr_features *out)
{
    vr_vad_params vad;
    vr_speech_seg seg;

    vr_estimate_noise(samples, noise_count, &vad);
    vr_detect_speech(samples, sample_count, &vad, &seg);

    if (!seg.end) return VR_ERR_DETECT;

    vr_extract_features(&seg, &vad, scratch, out);

    if (out->frame_count == 0) return VR_ERR_PARAM;

    return VR_OK;
}

void vr_average_features(const vr_features *a, const vr_features *b,
                         vr_features *out)
{
    int shorter, longer, i, j;
    const vr_features *s, *l;

    if (a->frame_count <= b->frame_count) {
        s = a; l = b;
    } else {
        s = b; l = a;
    }

    shorter = s->frame_count;
    longer = l->frame_count;

    out->magic = VR_MAGIC;
    out->frame_count = (uint16_t)longer;

    /* Average the frames, stretching the shorter template */
    for (i = 0; i < longer; i++) {
        int mapped = (shorter > 0) ? (i * shorter / longer) : 0;
        if (mapped >= shorter) mapped = shorter - 1;

        for (j = 0; j < VR_NUM_MFCC; j++) {
            float va = l->features[i * VR_NUM_MFCC + j];
            float vb = s->features[mapped * VR_NUM_MFCC + j];
            out->features[i * VR_NUM_MFCC + j] = (va + vb) * 0.5f;
        }
    }
}

int vr_recognize(const uint16_t *samples, uint16_t sample_count,
                 uint16_t noise_count,
                 const vr_features *models, int model_count,
                 vr_scratch *scratch,
                 int *best_index, uint32_t *best_dist)
{
    vr_features input;
    int ret, i;
    uint32_t dist;
    uint32_t min_dist = VR_ERR_NO_MATCH;
    uint32_t second_dist = VR_ERR_NO_MATCH;
    int min_idx = -1;

    ret = vr_train(samples, sample_count, noise_count, scratch, &input);
    if (ret != VR_OK) return ret;

    for (i = 0; i < model_count; i++) {
        if (models[i].magic != VR_MAGIC) continue;
        dist = vr_match(&input, &models[i]);
        if (dist < min_dist) {
            second_dist = min_dist;
            min_dist = dist;
            min_idx = i;
        } else if (dist < second_dist) {
            second_dist = dist;
        }
    }

    *best_index = min_idx;
    *best_dist = min_dist;

    /* Reject the match when the two best are too close */
    if (model_count >= 2 && second_dist != VR_ERR_NO_MATCH &&
        second_dist > 0) {
        float ratio = (float)min_dist / (float)second_dist;
        if (ratio > VR_REJECT_RATIO) {
            *best_dist = VR_ERR_NO_MATCH;
        }
    }

    return VR_OK;
}
