/*
 * voicercg.h
 * Isolated word recognition with MFCC features and DTW matching
 * 8 kHz 16 bit mono input, 512 point FFT, 24 mel filters, 12 coefficients
 *
 * License: Apache 2.0
 */

#ifndef VOICERCG_H
#define VOICERCG_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VR_SAMPLE_RATE      8000
#define VR_FFT_SIZE         512
#define VR_FFT_HALF         256
#define VR_FRAME_LEN        160
#define VR_FRAME_HOP        80
#define VR_NUM_MEL          24
#define VR_NUM_MFCC         12
#define VR_MAX_FRAMES       100
#define VR_NOISE_SAMPLES    2400

#define VR_ENERGY_RATE      9.4f
#define VR_ZEROCROSS_RATE   0.2f
#define VR_MATCH_THRESHOLD  245
#define VR_REJECT_RATIO     0.75f
#define VR_TEMPLATES_PER_KW 2

#define VR_OK               0
#define VR_ERR_DETECT       2
#define VR_ERR_PARAM        3
#define VR_ERR_NO_MATCH     0xFFFFFFFFU

#define VR_MAGIC            0x55AA

typedef struct {
    float re;
    float im;
} vr_complex;

typedef struct {
    uint32_t average;
    uint32_t energy;
    uint16_t noise;
    uint16_t zerocross;
} vr_vad_params;

typedef struct {
    const uint16_t *start;
    const uint16_t *end;
} vr_speech_seg;

typedef struct {
    uint16_t magic;
    uint16_t frame_count;
    float    features[VR_MAX_FRAMES * VR_NUM_MFCC];
} vr_features;

typedef struct {
    vr_complex buf[VR_FFT_SIZE];
} vr_scratch;

void vr_estimate_noise(const uint16_t *samples, uint16_t count,
                       vr_vad_params *out);

void vr_detect_speech(const uint16_t *samples, uint16_t count,
                      const vr_vad_params *vad, vr_speech_seg *out);

void vr_extract_features(const vr_speech_seg *seg,
                         const vr_vad_params *vad,
                         vr_scratch *scratch,
                         vr_features *out);

#define VR_NOISE_SUBTRACT   1.0f
#define VR_PEAK_FLOOR       0.003f
#define VR_FEATURE_SCALE    8.0f

void vr_extract_features_floor(const vr_speech_seg *seg, int lead,
                               vr_scratch *scratch, vr_features *out);

uint32_t vr_match(const vr_features *input, const vr_features *model);

int vr_recognize(const uint16_t *samples, uint16_t sample_count,
                 uint16_t noise_count,
                 const vr_features *models, int model_count,
                 vr_scratch *scratch,
                 int *best_index, uint32_t *best_dist);

int vr_train(const uint16_t *samples, uint16_t sample_count,
             uint16_t noise_count,
             vr_scratch *scratch,
             vr_features *out);

void vr_average_features(const vr_features *a, const vr_features *b,
                         vr_features *out);

#ifdef __cplusplus
}
#endif

#endif
