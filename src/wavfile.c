/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "wavfile.h"

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

size_t eb_wav_header(uint8_t out[44], uint32_t rate, uint32_t frames)
{
    uint32_t data = frames * 4u;
    memcpy(out, "RIFF", 4);
    put32(out + 4, 36u + data);
    memcpy(out + 8, "WAVEfmt ", 8);
    put32(out + 16, 16);
    put16(out + 20, 1);             /* PCM */
    put16(out + 22, 2);             /* channels */
    put32(out + 24, rate);
    put32(out + 28, rate * 4u);
    put16(out + 32, 4);             /* block align */
    put16(out + 34, 16);
    memcpy(out + 36, "data", 4);
    put32(out + 40, data);
    return 44;
}

void eb_wav_pcm16(const float *in, size_t n, uint8_t *out)
{
    size_t i;
    for (i = 0; i < n; i++) {
        double v = (double)in[i] * 32767.0;
        int s = v >= 32767.0 ? 32767 : (v <= -32768.0 ? -32768 : (int)v);     /* truncation toward zero, like numpy astype */
        out[2 * i] = (uint8_t)(s & 0xFF);
        out[2 * i + 1] = (uint8_t)((s >> 8) & 0xFF);
    }
}
