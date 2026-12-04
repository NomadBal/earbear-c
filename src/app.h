/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Program state and rules of EarBear that do not need Windows: bands, presets and scenes, volume, sleep timer, band
 * animation, user presets, toasts. Port of the logic of class App in earbear.py. Time is passed in (seconds on a
 * monotonic clock), nothing here reads a clock. */
#ifndef EB_APP_H
#define EB_APP_H

#include "engine.h"
#include "view.h"

#define EB_MAX_DIPS 32
#define EB_MAX_NAME 16

typedef struct { int on; int wave; double depth; int count; double speed; int down, up; } eb_anim;     /* wave: 0 random, 1 wave */

typedef struct {
    char name[EB_MAX_NAME + 1];
    double db[EB_BANDS];
    eb_binaural bin; eb_swell sw; eb_rhythm rh; eb_anim anim; double width;
} eb_user_preset;

typedef struct { int band; double t0, len, strength; } eb_dip;

typedef struct {
    double db[EB_BANDS];            /* what the sliders show, -60 = off */
    double mod[EB_BANDS];           /* animation offsets */
    double vol, width, tape;
    int playing, fade_on, wind_on, duck;
    eb_anim anim;
    eb_binaural bin; eb_swell sw; eb_rhythm rh;
    char cur[EB_MAX_NAME + 1];      /* highlighted preset ("" = none) */
    eb_user_preset user[EB_MAX_USER_PRESETS]; int n_user;
    int sleep_minutes; double timer_end, timer_len;       /* timer_end < 0: not running */
    double t_start, next_pulse, slew_until, safe_until;
    eb_dip dips[EB_MAX_DIPS]; int n_dips;
    eb_rng rng;
    char toast[96]; int toast_level; double toast_until;
    int trim_dirty;                 /* unused since b2: the engine follows the loudness itself; kept so older callers compile */
    int glide_on;                   /* option: smooth transitions */
    int loud_on;                    /* option: even out the loudness the ear hears between presets */
    int gl_on; double gl_dur, gl_t0, gl_old[EB_BANDS], goal[EB_BANDS];   /* band glide: db moves from gl_old to goal */
    int dirty;                      /* something visible changed */
    int cue_every_min, cue_on; double cue_acc;
    int chime_kind;
    int cycle, cycle_every;         /* preset rotation on/off and its period in seconds */
    double cycle_next;
    double focus_f, focus_slope;    /* focus band (EQ): centre Hz and dB per octave */
    int tape_mode;                  /* 0 none, 1 slower, 2 faster, 3 drift */
    double t_alt;
    double cue_secs_left;           /* seconds until the next time cue while running */
    double te_seen; int last_sec;   /* tick bookkeeping */
} eb_app;

enum { EB_EV_TIMER_ENDED = 1, EB_EV_CUE = 2 };

void eb_app_init(eb_app *a, double now, uint64_t seed);

/* Every change of the bands as a whole (preset, reset, level, random) glides there instead of jumping, so the sound never lurches.
 * Duration = max(EB_GLIDE_MIN_S, biggest band change / EB_GLIDE_MAX_DBS): a small change takes 2 s, a full swing of 60 dB takes 4 s.
 * Can be switched off (glide_on = 0): then changes are instant. A hand drag of one band cancels the glide. db[] is what is shown and heard now; eb_app_goal() is where it is
 * going (what gets saved). eb_app_settle() finishes a glide at once (tests, quit). */
#define EB_GLIDE_MIN_S 2.0     /* a change never takes less than this */
#define EB_GLIDE_MAX_DBS 15.0  /* no band moves faster than this: 30 dB (25% -> 75% of the slider) in 2 s */
const double *eb_app_goal(const eb_app *a);
void eb_app_settle(eb_app *a);

/* panel actions */
void eb_app_set_focus(eb_app *a, double freq, double slope, double now);
void eb_app_set_tape_mode(eb_app *a, int mode, double now);
void eb_app_set_cycle(eb_app *a, int on, double now);
void eb_app_set_cycle_every(eb_app *a, int secs, double now);
void eb_app_toggle_cue(eb_app *a);
void eb_app_add_cue(eb_app *a, int minutes);
void eb_app_reset_cue(eb_app *a);

/* actions (each marks the app dirty) */
int eb_app_use_preset(eb_app *a, const char *name, double now);       /* 0 ok, 1 unknown name */
void eb_app_reset(eb_app *a, double now);
void eb_app_randomize(eb_app *a, double now);
void eb_app_sweep(eb_app *a, double now);
void eb_app_level(eb_app *a, int dir, double size, double now);
void eb_app_set_vol(eb_app *a, double v);
void eb_app_set_band(eb_app *a, int band, double db);
void eb_app_set_play(eb_app *a, int playing);
void eb_app_toggle_anim(eb_app *a);
void eb_app_toggle_sleep(eb_app *a, double now);
void eb_app_add_sleep(eb_app *a, int minutes, double now);
void eb_app_reset_sleep(eb_app *a, double now);
void eb_app_set_sleep_minutes(eb_app *a, int minutes, double now);
int eb_app_save_user(eb_app *a, const char *name, double now);        /* 0 ok, 1 invalid name, 2 full */
void eb_app_delete_user(eb_app *a, const char *name, double now);
void eb_app_say(eb_app *a, const char *text, double secs, int level, double now);

/* periodic work, every 60 ms; returns EB_EV_* bits */
int eb_app_tick(eb_app *a, double now, double dt);

/* level of band i as heard and shown (animation offset included while it runs) */
double eb_app_shown_db(const eb_app *a, int i);

/* views of the state */
void eb_app_view_state(const eb_app *a, double now, const eb_theme *th, eb_view_state *st);
void eb_app_engine_params(const eb_app *a, double now, eb_engine_params *p);

/* Suggested file name of a WAV export: "<preset>-<minutes>min.wav", or "custom-<minutes>min.wav" when no preset is active (the bands
 * were edited by hand). Characters Windows does not allow in a file name become '_'. UTF-8. Returns the length, 0 if cap is too small. */
size_t eb_app_export_name(const eb_app *a, int minutes, char *out, size_t cap);

/* "1:30", "90m", "2h", "1h30" ... -> minutes, or -1 when not understood */
int eb_parse_minutes(const char *text);

#endif
