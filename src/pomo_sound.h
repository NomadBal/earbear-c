/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sound.h - the two notification sounds, synthesised at run time (no audio files in the exe).
 * Pure C, no Windows code: tested on Linux. Mono, 16 bit, 22050 Hz.
 * Every sound ends with a stretch of silence, so a looped playback has a pause between repetitions. */
#ifndef EB_POMO_SOUND_H
#define EB_POMO_SOUND_H

#include <stddef.h>
#include <stdint.h>

#define EB_SND_OFF 0
#define EB_SND_DING 1 /* "di-di-di-ding": three short rising notes and a bright ring */
#define EB_SND_PLIP 2 /* "pli-plu-pli-plu": soft water-drop notes */

#define EB_SND_RATE 22050
#define EB_SND_MAX_SAMPLES 98304
#define EB_SND_PEAK 0.40 /* never above 40% of full scale, so it is never sudden or loud */

/* Writes PCM samples, returns how many (0 for an unknown kind or a too small buffer). */
size_t eb_pomo_sound_render(int kind, int16_t *out, size_t max_samples);

/* Writes a complete .wav file (44 byte header + PCM) into buf; returns its size, 0 on failure. */
size_t eb_pomo_sound_wav(int kind, uint8_t *buf, size_t buf_size);

#endif
