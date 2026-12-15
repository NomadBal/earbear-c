/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Audio output on Windows: a producer thread runs the engine and keeps about a quarter of a second of blocks ready, a WASAPI render
 * thread (shared mode, event driven) copies them to the sound card. The format is 44100 Hz float stereo converted by Windows; when the
 * device refuses it, the device's own mix format is used and the engine runs at its rate. The default output device is watched through
 * Windows' device notifications (instant) and a slow poll as a safety net. When it changes, or the device disappears, the interface is told
 * at once (EB_AUDIO_DEVICE_CHANGED), the stream moves to the new device and the noise fades in again, unless "pause on change" is set:
 * then playback is paused and the stream still opens on the new device, silent. */
#ifndef EB_AUDIO_H
#define EB_AUDIO_H

#include <windows.h>
#include "engine.h"

enum { EB_AUDIO_DEVICE_CHANGED = 1, EB_AUDIO_FAILED = 2, EB_AUDIO_STARTED = 3 };
#include <stddef.h>
#include <stdint.h>

typedef void (*eb_audio_notify)(void *ctx, int event);     /* called from the audio thread: only post a message */

typedef struct eb_audio eb_audio;

eb_audio *eb_audio_create(eb_audio_notify notify, void *ctx);
void eb_audio_destroy(eb_audio *a);

void eb_audio_set_params(eb_audio *a, const eb_engine_params *p);     /* any thread */
void eb_audio_set_pause_on_change(eb_audio *a, int on);
void eb_audio_request_chime(eb_audio *a);
/* A short mono sound (16 bit, src_rate Hz) mixed over the output, even while the noise is paused; loop repeats it until stopped. */
void eb_audio_play_shot(eb_audio *a, const int16_t *pcm, size_t n, int src_rate, int loop);
void eb_audio_stop_shot(eb_audio *a);
int eb_audio_set_chime_kind(eb_audio *a, int kind);
int eb_audio_chiming(eb_audio *a);
void eb_audio_device_name(eb_audio *a, char *out, int cap);          /* friendly name of the current output, UTF-8 */
/* Identity of the output device the stream plays on (a hash of its Windows id), and of the one it played on before the last change; 0 = unknown. */
unsigned eb_audio_device_hash(void);
unsigned eb_audio_prev_device_hash(void);
int eb_audio_rate(void);                                             /* rate of the engine now (44100 unless the device needed its own) */

#endif
