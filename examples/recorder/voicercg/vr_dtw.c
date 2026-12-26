/*
 * vr_dtw.c
 * Constrained dynamic time warping
 *
 * License: Apache 2.0
 */

#include "voicercg.h"
#include <math.h>
#include <string.h>

static float frame_distance(const float *a, const float *b)
{
    float sum = 0.0f;
    int i;
    for (i = 0; i < VR_NUM_MFCC; i++) {
        float d = a[i] - b[i];
        sum += d * d;
    }
    return sqrtf(sum);
}

static int in_band(int i, int j, int n, int m)
{
    int band, expected, delta;
    float slope;

    if (n == 0 || m == 0) return 0;

    slope = (float)m / (float)n;
    band = (n > m) ? (n - m) : (m - n);
    band = band / 3 + 2;

    expected = (int)(i * slope + 0.5f);
    delta = (j > expected) ? (j - expected) : (expected - j);
    return delta <= band;
}

static float cost_prev[VR_MAX_FRAMES];
static float cost_curr[VR_MAX_FRAMES];

uint32_t vr_match(const vr_features *input, const vr_features *model)
{
    int n, m, i, j, path_len;
    float d, c1, c2, c3, best, total;

    if (!input || !model) return VR_ERR_NO_MATCH;

    n = input->frame_count;
    m = model->frame_count;

    if (n == 0 || m == 0) return VR_ERR_NO_MATCH;
    if (n > 2 * m || m > 2 * n) return VR_ERR_NO_MATCH;

    for (j = 0; j < m; j++)
        cost_prev[j] = 1e18f;

    if (in_band(0, 0, n, m)) {
        cost_prev[0] = frame_distance(
            &input->features[0],
            &model->features[0]);
    }

    for (j = 1; j < m; j++) {
        if (!in_band(0, j, n, m)) continue;
        d = frame_distance(&input->features[0],
                           &model->features[j * VR_NUM_MFCC]);
        cost_prev[j] = cost_prev[j - 1] + d;
    }

    for (i = 1; i < n; i++) {
        for (j = 0; j < m; j++)
            cost_curr[j] = 1e18f;

        for (j = 0; j < m; j++) {
            if (!in_band(i, j, n, m)) continue;

            d = frame_distance(&input->features[i * VR_NUM_MFCC],
                               &model->features[j * VR_NUM_MFCC]);

            c1 = cost_prev[j];
            c2 = (j > 0) ? cost_curr[j - 1] : 1e18f;
            c3 = (j > 0) ? cost_prev[j - 1] : 1e18f;

            best = c1;
            if (c2 < best) best = c2;
            if (c3 < best) best = c3;

            cost_curr[j] = best + d;
        }

        memcpy(cost_prev, cost_curr, m * sizeof(float));
    }

    total = cost_prev[m - 1];
    path_len = (n + m) / 2;
    if (path_len == 0) path_len = 1;

    return (uint32_t)(total / (float)path_len);
}
