/*
 * vr_mfcc.c
 * MFCC feature extraction
 *
 * License: Apache 2.0
 */

#include "voicercg.h"
#include <math.h>
#include <string.h>

#include "vr_tables.h"

void vr_fft(vr_complex *buf, int n);
void vr_fft_power(vr_complex *buf, int n);

static const uint16_t mel_centers[VR_NUM_MEL] = {
    11, 22, 33, 44, 55, 66, 77, 88, 99, 110, 121, 134,
    152, 171, 191, 214, 237, 263, 291, 321, 354, 389, 427, 468
};

static void apply_hamming(const uint16_t *samples, int mid,
                          vr_complex *out)
{
    int i;

    for (i = 0; i < VR_FRAME_LEN; i++) {
        float s = (float)((int)samples[i] - mid);
        out[i].re = s * hamming_win[i];
        out[i].im = 0.0f;
    }
    for (i = VR_FRAME_LEN; i < VR_FFT_SIZE; i++) {
        out[i].re = 0.0f;
        out[i].im = 0.0f;
    }
}

static void apply_mel_filterbank(const vr_complex *spectrum, float *energies)
{
    int f, k;

    for (f = 0; f < VR_NUM_MEL; f++) {
        int left   = (f == 0) ? 0 : mel_centers[f - 1];
        int center = mel_centers[f];
        int right  = (f == VR_NUM_MEL - 1) ? VR_FFT_HALF : mel_centers[f + 1];
        float sum = 0.0f;

        for (k = left; k < center; k++) {
            float w = (float)(k - left) / (float)(center - left);
            sum += spectrum[k].re * w;
        }

        sum += spectrum[center].re;

        for (k = center + 1; k <= right; k++) {
            float w = (float)(right - k) / (float)(right - center);
            sum += spectrum[k].re * w;
        }

        energies[f] = sum;
    }
}

static void apply_dct(const float *mel_log, float *mfcc)
{
    int i, j;

    for (i = 0; i < VR_NUM_MFCC; i++) {
        float sum = 0.0f;
        const float *row = &dct_matrix[i * VR_NUM_MEL];
        for (j = 0; j < VR_NUM_MEL; j++) {
            sum += mel_log[j] * row[j];
        }
        mfcc[i] = sum;
    }
}

void vr_extract_features(const vr_speech_seg *seg,
                         const vr_vad_params *vad,
                         vr_scratch *scratch,
                         vr_features *out)
{
    int total, offset, frame_idx, i;
    float mel_e[VR_NUM_MEL];

    (void)vad;

    memset(out, 0, sizeof(*out));
    out->magic = VR_MAGIC;
    out->frame_count = 0;

    if (!seg->start || !seg->end || seg->end <= seg->start)
        return;

    total = (int)(seg->end - seg->start);
    frame_idx = 0;
    offset = 0;

    while (offset + VR_FRAME_LEN <= total && frame_idx < VR_MAX_FRAMES) {

        apply_hamming(seg->start + offset, 32768, scratch->buf);
        vr_fft(scratch->buf, VR_FFT_SIZE);
        vr_fft_power(scratch->buf, VR_FFT_SIZE);
        apply_mel_filterbank(scratch->buf, mel_e);

        for (i = 0; i < VR_NUM_MEL; i++) {
            if (mel_e[i] < 1.0f)
                mel_e[i] = 1.0f;
            mel_e[i] = logf(mel_e[i]);
        }

        apply_dct(mel_e, &out->features[frame_idx * VR_NUM_MFCC]);

        frame_idx++;
        offset += VR_FRAME_HOP;
    }

    out->frame_count = (uint16_t)frame_idx;
}

/*
 * Extraction for a live microphone
 * The first lead samples are background noise and get subtracted.
 */
void vr_extract_features_floor(const vr_speech_seg *seg, int lead,
                               vr_scratch *scratch, vr_features *out)
{
    static float mel[VR_MAX_FRAMES][VR_NUM_MEL];
    float noise[VR_NUM_MEL], mean, top = 1.0f, floor_e;
    int total, offset, frames = 0, quiet = 0, i, k;

    memset(out, 0, sizeof(*out));
    out->magic = VR_MAGIC;

    if (!seg->start || !seg->end || seg->end <= seg->start)
        return;
    total = (int)(seg->end - seg->start);

    for (i = 0; i < VR_NUM_MEL; i++)
        noise[i] = 0.0f;

    for (offset = 0; offset + VR_FRAME_LEN <= lead; offset += VR_FRAME_HOP) {
        apply_hamming(seg->start + offset, 32768, scratch->buf);
        vr_fft(scratch->buf, VR_FFT_SIZE);
        vr_fft_power(scratch->buf, VR_FFT_SIZE);
        apply_mel_filterbank(scratch->buf, mel[0]);
        for (i = 0; i < VR_NUM_MEL; i++)
            noise[i] += mel[0][i];
        quiet++;
    }
    for (i = 0; i < VR_NUM_MEL; i++)
        noise[i] = quiet ? noise[i] / (float)quiet : 0.0f;

    while (offset + VR_FRAME_LEN <= total && frames < VR_MAX_FRAMES) {
        apply_hamming(seg->start + offset, 32768, scratch->buf);
        vr_fft(scratch->buf, VR_FFT_SIZE);
        vr_fft_power(scratch->buf, VR_FFT_SIZE);
        apply_mel_filterbank(scratch->buf, mel[frames]);
        for (i = 0; i < VR_NUM_MEL; i++) {
            float e = mel[frames][i] - VR_NOISE_SUBTRACT * noise[i];

            if (e < 0.0f)
                e = 0.0f;
            if (e > top)
                top = e;
            mel[frames][i] = e;
        }
        frames++;
        offset += VR_FRAME_HOP;
    }
    if (frames == 0)
        return;

    floor_e = top * VR_PEAK_FLOOR;
    if (floor_e < 1.0f)
        floor_e = 1.0f;

    for (k = 0; k < frames; k++) {
        for (i = 0; i < VR_NUM_MEL; i++) {
            float e = mel[k][i];

            mel[k][i] = logf(e < floor_e ? floor_e : e);
        }
        apply_dct(mel[k], &out->features[k * VR_NUM_MFCC]);
    }

    for (i = 0; i < VR_NUM_MFCC; i++) {
        mean = 0.0f;
        for (k = 0; k < frames; k++)
            mean += out->features[k * VR_NUM_MFCC + i];
        mean /= (float)frames;
        for (k = 0; k < frames; k++) {
            float *f = &out->features[k * VR_NUM_MFCC + i];

            *f = (*f - mean) * VR_FEATURE_SCALE;
        }
    }
    out->frame_count = (uint16_t)frames;
}
