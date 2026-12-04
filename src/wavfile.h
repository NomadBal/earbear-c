/* SPDX-License-Identifier: GPL-3.0-or-later */
/* 16-bit PCM WAV pieces. No file access: the caller writes what these produce. Pure code. */
#ifndef EB_WAVFILE_H
#define EB_WAVFILE_H

#include <stddef.h>
#include <stdint.h>

/* 44-byte RIFF header for `frames` stereo frames of 16 bit PCM at `rate` Hz. Returns 44. */
size_t eb_wav_header(uint8_t out[44], uint32_t rate, uint32_t frames);

/* Converts n interleaved float samples (-1..1, already limited) to little-endian 16 bit, like (x * 32767) -> int16. */
void eb_wav_pcm16(const float *in, size_t n, uint8_t *out);

#endif
