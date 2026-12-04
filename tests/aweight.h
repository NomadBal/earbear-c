/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A-weighted level of one block of EB_HOP stereo frames (left channel), in dB. Test helper, shared by the loudness tests. */
#ifndef EB_TEST_AWEIGHT_H
#define EB_TEST_AWEIGHT_H

#include <math.h>
#include "../src/engine.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double tw_aw(double f)
{
    double f2 = f * f, ra = 12194.0 * 12194.0 * f2 * f2 / ((f2 + 20.6 * 20.6) * sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
    return ra * ra * pow(10, 0.2);
}

static void tw_fft(double *re, double *im, int n)
{
    int i, j = 0, k, len;
    for (i = 1; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (len = 2; len <= n; len <<= 1)
        for (i = 0; i < n; i += len)
            for (k = 0; k < len / 2; k++) {
                double a = -2 * M_PI * k / len, wr = cos(a), wi = sin(a);
                double xr = re[i + k + len / 2] * wr - im[i + k + len / 2] * wi, xi = re[i + k + len / 2] * wi + im[i + k + len / 2] * wr;
                re[i + k + len / 2] = re[i + k] - xr; im[i + k + len / 2] = im[i + k] - xi;
                re[i + k] += xr; im[i + k] += xi;
            }
}

static double a_level_block(const float *o)
{
    enum { W = EB_HOP };
    static double re[W], im[W];
    double s = 0;
    int k;
    for (k = 0; k < W; k++) { re[k] = o[2 * k] * (0.5 - 0.5 * cos(2 * M_PI * k / W)); im[k] = 0; }
    tw_fft(re, im, W);
    for (k = 1; k < W / 2; k++) s += (re[k] * re[k] + im[k] * im[k]) * tw_aw(k * 44100.0 / W);
    return 10 * log10(s / ((double)W * W * 0.375 / 2) + 1e-20);
}

#endif
