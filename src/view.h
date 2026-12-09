/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The player part of the EarBear window (860 px wide), drawn on an eb_canvas. All layout numbers come from the mockups,
 * which come from earbear.py (draw_player, volume_row, chips, clock). Pure code: no Windows headers. */
#ifndef EB_VIEW_H
#define EB_VIEW_H

#include "canvas.h"
#include "theme.h"

#define EB_VIEW_W 860
#define EB_MINI_W 360           /* the compact view (Python: canvas 360 x 92; with the frame and title bar the window is 362 x 119) */
#define EB_MINI_H 92
#define EB_NAME_MAX 16
#define EB_BAND_X0 128          /* centre of the first band slider; the others follow every 67 px */
#define EB_BAND_DX 67
#define EB_BAND_TOP 88          /* knob y at 0 dB; -60 dB is at EB_BAND_BOT */
#define EB_BAND_BOT 240

enum { EB_HIT_BAND, EB_HIT_VOL, EB_HIT_BTN, EB_HIT_PRESET, EB_HIT_TRASH, EB_HIT_PLUS, EB_HIT_SLEEP_PLAY, EB_HIT_SLEEP_ADD,
       EB_HIT_SLEEP_RESET, EB_HIT_CLOCK, EB_HIT_DLG_YES, EB_HIT_DLG_NO };
enum { EB_BTN_GEAR, EB_BTN_HELP, EB_BTN_MINI, EB_BTN_RESET, EB_BTN_DOWN, EB_BTN_PLAY, EB_BTN_UP, EB_BTN_WAVE, EB_BTN_TUNE, EB_BTN_TIMER, EB_BTN_TIMER_GO };
/* preset chip kinds in EB_HIT_PRESET: b = 0 built-in (a = index in EB_PRESET_NAMES), 1 Random, 2 user (a = index) */

typedef struct {
    int x0, y0, x1, y1;             /* hit rectangle, window client coordinates */
    int kind, a, b;
    const char *tip;                /* tooltip text or NULL; points to static text or to the state's user names */
    char tipbuf[40];                /* tooltip text built on the fly (band frequency, +5m ...) */
} eb_hit;

/* A press ripple: the rect of the control, the step 0..5 of the ripple (0.3 s in 6 steps). */
struct eb_fx { int x0, y0, x1, y1, step; };
typedef struct eb_fx eb_fx;

typedef struct {
    const eb_theme *th;
    eb_hit *hits; int n_hits, max_hits;     /* optional: filled while drawing (set n_hits to 0 first) */
    double vol;                         /* 0..1 */
    int playing;
    int mini;                           /* the compact view: play, volume and the way back */
    int pomo_feature, timer_open;       /* the timer button is shown; the timer panel is open (the button is lit) */
    int pomo_refs;                      /* compact view: the timer shows above the volume (only while it has been started) */
    int pomo_numbers, pomo_running, pomo_permille;
    char pomo_clock[16]; const char *pomo_phase;
    double db[EB_BANDS];                /* -60 (off) .. 0 */
    char user[EB_MAX_USER_PRESETS][EB_NAME_MAX + 1];
    int n_user;
    const char *cur_preset;             /* name of the highlighted preset or NULL */
    int anim_on, ext, sett, about;      /* state of the toolbar buttons */
    int naming;                         /* the "+" chip is highlighted and the name box is shown */
    const char *name_text;              /* text typed in the name box (NULL = empty) */
    int timer_secs;                     /* running sleep timer, seconds left; -1 = not running */
    int sleep_minutes;                  /* shown when not running */
    const char *toast; int toast_level; /* 0 info, 1 warning, 2 error */
    const char *msg; eb_rgb msg_col;    /* feedback under the sleep timer title (may hold '\n') */
    const char *tip; int tip_x0, tip_y0, tip_w;     /* tooltip box (left edge, top, width) */
    double squash_u[EB_BANDS + 1];      /* how far each knob is squashed, 0..1 in steps of 1/8 (index EB_BANDS = the volume knob) */
    const struct eb_fx *fx; int n_fx;   /* press ripples to draw on top (window coordinates) */
    const char *dlg_title, *dlg_text, *dlg_yes;     /* a question box drawn inside the window (NULL title = none); while it is open the
                                                       hit list holds only its two buttons: EB_HIT_DLG_YES and EB_HIT_DLG_NO */
} eb_view_state;

#define EB_SQUASH_VOL 100

void eb_view_state_default(eb_view_state *st, const eb_theme *th);

/* Height the player needs (the window client height), measured with the given text backend. 0 on error. */
int eb_view_height(const eb_text_ops *text, const eb_view_state *st);

/* Draws the player on cv (at least EB_VIEW_W wide and eb_view_height() tall). Returns the height used, 0 on error. */
int eb_view_player(eb_canvas *cv, const eb_view_state *st);

#endif
