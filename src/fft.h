/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Inverse real FFT used by the spectral synthesis (numpy.fft.irfft of length N, N a power of two). */
#ifndef EB_FFT_H
#define EB_FFT_H

#include "eb.h"

/* re/im: N/2 + 1 bins. out: N real samples, scaled by 1/N like numpy. The imaginary part of bin 0 and of bin N/2 is
 * ignored, as numpy does. Returns 0 on success, 1 on a bad size. scratch must hold 2 * N doubles. */
int eb_irfft(const double *re, const double *im, int N, double *out, double *scratch);

#endif
