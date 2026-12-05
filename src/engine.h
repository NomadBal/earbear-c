/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Ten-band noise engine: random-phase spectral synthesis with overlap-add, plus binaural, swell and rhythm layers, the
 * chimes and the output safety stage. A port of class Engine of earbear.py. Pure code: no clock, no threads, no files;
 * the caller runs eb_engine_step() once per block (EB_HOP frames) and decides what to do with the samples. */
#ifndef EB_ENGINE_H
#define EB_ENGINE_H

#include <stdint.h>
#include "eb.h"
#include "rng.h"

#define EB_N 4096           /* synthesis window */
#define EB_HOP 2048         /* hop: samples produced per block */
#define EB_DB_MIN (-60.0)   /* slider floor: the band is off */
#define EB_DB_OFF (-90.0)   /* what "off" means inside the engine */

enum { EB_RH_SINGLE, EB_RH_DOUBLE, EB_RH_TRAIN, EB_RH_HEARTBEAT, EB_RH_DROPS, EB_RH_CRACKLE,
       EB_RH_STORM };                 /* Storm: soft Drops plus, now and then, a very low thunder far away */
enum { EB_CHIME_BELL, EB_CHIME_GLASS, EB_CHIME_MARIMBA, EB_CHIME_BOWL };

typedef struct { int on; double carrier, beat, level; } eb_binaural;
typedef struct { int on; double depth, period; } eb_swell;
typedef struct { int on; int pattern; double bpm, drops, tone, decay, level; } eb_rhythm;

/* Everything the interface can change while playing. The caller copies it under its own lock and passes the copy. */
typedef struct {
    double target_db[EB_BANDS];     /* wanted band levels in dB, final: EB_DB_OFF (-90) for a band that is off */
    double vol;                     /* 0..1 */
    double width;                   /* stereo spread 0..2.5 */
    double tape;                    /* pitch drift -1..1 */
    double wind;                    /* sleep wind-down gain 1..0 */
    int playing, fade_on, duck_media;
    int loud;                       /* even out the loudness the ear hears (A-weighted) between presets, not only the rms */
    int slew_active;                /* a preset change is gliding in */
    int safe_active;                /* a recent start or volume jump: rises are slow */
    eb_binaural bin;
    eb_swell sw;
    eb_rhythm rh;
} eb_engine_params;

typedef struct eb_engine eb_engine;

eb_engine *eb_engine_new(int fs, uint64_t seed);
void eb_engine_free(eb_engine *e);
int eb_engine_set_rate(eb_engine *e, int fs);        /* output device changed; 0 on success */
void eb_engine_request_chime(eb_engine *e);          /* the next blocks start the chime (noise ducks first) */
int eb_engine_chiming(const eb_engine *e);
int eb_engine_set_chime_kind(eb_engine *e, int kind);

/* Loudness trim of a set of band levels (keeps the perceived loudness constant across presets). */
double eb_engine_trim_for(const eb_engine *e, const double db[EB_BANDS], int loud);

/* One block. out gets EB_HOP stereo frames, interleaved float. Returns 1 if the block holds sound, 0 if the engine is
 * silent and paused (out is then zeroed and the caller can sleep longer), -1 on an internal error. */
int eb_engine_step(eb_engine *e, const eb_engine_params *p, float *out);

/* Offline render for the WAV export: one block of the current sound with the same trim as live. fade 0..1 is applied
 * as in the Python export. out: EB_HOP stereo frames, interleaved float in -1..1. */
int eb_engine_render_block(eb_engine *e, const double db[EB_BANDS], int loud, double tape, double width, const eb_binaural *bin,
                           const eb_swell *sw, const eb_rhythm *rh, double fade, float *out);

/* exposed for tests */
double eb_low_boost(double f);
void eb_engine_reset_layers(eb_engine *e);

#endif
