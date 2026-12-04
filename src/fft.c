/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include "fft.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* in-place iterative radix-2 complex inverse transform (positive exponent), no scaling */
static void ifft_c(double *a, int n)
{
    int i, j = 0, k, len;
    for (i = 1; i < n; i++) {
        int bit = n >> 1;
        double tr, ti;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            tr = a[2 * i]; ti = a[2 * i + 1];
            a[2 * i] = a[2 * j]; a[2 * i + 1] = a[2 * j + 1];
            a[2 * j] = tr; a[2 * j + 1] = ti;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        double ang = 2.0 * M_PI / len;
        for (i = 0; i < n; i += len) {
            for (k = 0; k < len / 2; k++) {
                double wr = cos(ang * k), wi = sin(ang * k);
                int p = 2 * (i + k), q = 2 * (i + k + len / 2);
                double xr = a[q] * wr - a[q + 1] * wi, xi = a[q] * wi + a[q + 1] * wr;
                a[q] = a[p] - xr; a[q + 1] = a[p + 1] - xi;
                a[p] += xr; a[p + 1] += xi;
            }
        }
    }
}

int eb_irfft(const double *re, const double *im, int N, double *out, double *scratch)
{
    int k;
    if (N < 4 || (N & (N - 1)))
        return 1;
    for (k = 0; k <= N / 2; k++) {
        double r = re[k], i = (k == 0 || k == N / 2) ? 0.0 : im[k];
        scratch[2 * k] = r;
        scratch[2 * k + 1] = i;
        if (k > 0 && k < N / 2) {
            scratch[2 * (N - k)] = r;
            scratch[2 * (N - k) + 1] = -i;
        }
    }
    ifft_c(scratch, N);
    for (k = 0; k < N; k++)
        out[k] = scratch[2 * k] / N;
    return 0;
}
