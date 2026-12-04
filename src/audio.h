/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Audio output on Windows: a producer thread runs the engine and keeps about a quarter of a second of blocks ready,
 * a WASAPI render thread (shared mode, event driven, 44100 Hz float stereo, converted by Windows when the device runs at
 * another rate) copies them to the sound card. The default output device is polled twice a second: when it changes the
 * stream moves to the new device, the noise fades in again and the interface is told. */
#ifndef EB_AUDIO_H
#define EB_AUDIO_H

#include <windows.h>
#include "engine.h"

enum { EB_AUDIO_DEVICE_CHANGED = 1, EB_AUDIO_FAILED = 2, EB_AUDIO_STARTED = 3 };
typedef void (*eb_audio_notify)(void *ctx, int event);     /* called from the audio thread: only post a message */

typedef struct eb_audio eb_audio;

eb_audio *eb_audio_create(eb_audio_notify notify, void *ctx);
void eb_audio_destroy(eb_audio *a);

void eb_audio_set_params(eb_audio *a, const eb_engine_params *p);     /* any thread */
double eb_audio_trim_for(eb_audio *a, const double db[EB_BANDS]);
void eb_audio_request_chime(eb_audio *a);
int eb_audio_set_chime_kind(eb_audio *a, int kind);
int eb_audio_chiming(eb_audio *a);
void eb_audio_device_name(eb_audio *a, char *out, int cap);          /* friendly name of the current output, UTF-8 */
int eb_audio_rate(void);                                             /* 44100 */

#endif
