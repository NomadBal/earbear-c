/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The Pomodoro timer inside EarBear (merged from TimerBear): state, actions, text for the screen and the settings keys. Pure code:
 * no Windows, no clock (the caller passes elapsed seconds), so it is tested on Linux. The cycle itself is in cycle.c. */
#ifndef EB_POMO_H
#define EB_POMO_H

#include <stddef.h>
#include "cycle.h"
#include "pomo_sound.h"

enum { EB_POMO_FOCUS, EB_POMO_SHORT, EB_POMO_LONG, EB_POMO_SESSIONS, EB_POMO_FIELDS };     /* the four numbers of the cycle */

typedef struct {
    int feature;                    /* Settings option: off removes the button and the panel and stops the timer */
    int on;                         /* the tick box at the top of the panel: off stops the timer and hides it from the compact view */
    eb_cycle cy;
    int show_numbers;               /* off: no digits in the panel and the compact view, a bar or a pie instead */
    int sound;                      /* EB_SND_OFF, EB_SND_DING, EB_SND_PLIP */
    int sound_repeat;               /* keep ringing until the next click (only with auto-start off) */
    eb_cycle_cfg presets[2];
    double carry_ms;                /* fraction of a millisecond not yet given to the cycle */
} eb_pomo;

void eb_pomo_init(eb_pomo *p);
int eb_pomo_active(const eb_pomo *p);                          /* feature and tick box both on */

/* Seconds that went by since the last call. Returns how many phases ended, the kind of the last one in *done (may be NULL).
 * A step over 2 s (sleep, a stalled program) is not counted; nothing counts while stopped or inactive. */
int eb_pomo_tick(eb_pomo *p, double dt_s, eb_phase *done);

void eb_pomo_toggle(eb_pomo *p);                               /* start / pause */
void eb_pomo_skip(eb_pomo *p);
void eb_pomo_reset(eb_pomo *p);                                /* back to focus 1, stopped */
void eb_pomo_set_feature(eb_pomo *p, int on);
void eb_pomo_set_on(eb_pomo *p, int on);

int eb_pomo_field(const eb_pomo *p, int field);                /* minutes (or sessions) */
void eb_pomo_set_field(eb_pomo *p, int field, double value);   /* clamped, the elapsed time of the running phase is kept */
void eb_pomo_step_field(eb_pomo *p, int field, int delta);
void eb_pomo_set_auto(eb_pomo *p, int on);
void eb_pomo_set_sound(eb_pomo *p, int sound);
void eb_pomo_load_preset(eb_pomo *p, int slot);                /* 0 or 1 */
void eb_pomo_save_preset(eb_pomo *p, int slot);
void eb_pomo_defaults(eb_pomo *p);                             /* durations, sessions and auto-start back to 25/5/15 x 4 */

/* Text: remaining time of the phase ("24:59"; hours appear from 100 minutes: "1:40:00"), phase name, one-line preset summary. */
void eb_pomo_clock(const eb_pomo *p, char *out, size_t cap);
const char *eb_pomo_phase_name(eb_phase ph);
void eb_pomo_preset_text(const eb_cycle_cfg *c, char *out, size_t cap);        /* "25 / 5 / 15 x 4" */

/* settings.ini: keys pomo_<name>. set_key returns 1 if the key was one of ours. */
int eb_pomo_set_key(eb_pomo *p, const char *name, double v);
size_t eb_pomo_format(const eb_pomo *p, char *buf, size_t cap);               /* appends nothing past cap; returns the length written */

#endif
