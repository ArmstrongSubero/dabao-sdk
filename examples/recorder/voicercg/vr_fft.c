/*
 * vr_fft.c
 * Radix 2 FFT
 *
 * License: Apache 2.0
 */

#include "voicercg.h"

#include "vr_tables.h"

static void bit_reverse(vr_complex *buf, int n)
{
    int i, j, k;

    for (i = 1, j = 0; i < n; i++) {
        k = n >> 1;
        while (j & k) {
            j ^= k;
            k >>= 1;
        }
        j ^= k;
        if (i < j) {
            vr_complex tmp = buf[i];
            buf[i] = buf[j];
            buf[j] = tmp;
        }
    }
}

void vr_fft(vr_complex *buf, int n)
{
    int stage, k, j, half, step;
    float wr, wi, tr, ti;

    bit_reverse(buf, n);

    for (stage = 2; stage <= n; stage <<= 1) {
        half = stage >> 1;
        step = n / stage;

        for (k = 0; k < n; k += stage) {
            for (j = 0; j < half; j++) {
                int tidx = j * step;
                wr = twiddle_re[tidx];
                wi = twiddle_im[tidx];

                tr = buf[k + j + half].re * wr - buf[k + j + half].im * wi;
                ti = buf[k + j + half].re * wi + buf[k + j + half].im * wr;

                buf[k + j + half].re = buf[k + j].re - tr;
                buf[k + j + half].im = buf[k + j].im - ti;
                buf[k + j].re += tr;
                buf[k + j].im += ti;
            }
        }
    }
}

void vr_fft_power(vr_complex *buf, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        buf[i].re = buf[i].re * buf[i].re + buf[i].im * buf[i].im;
        buf[i].im = 0.0f;
    }
}
