/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The side panel (extended options, settings, About): layout and drawing, 440 px wide, as tall as its content. The caller scrolls it.
 * Port of draw_pc, card, bar and the sec_* functions of earbear.py. Pure code. */
#ifndef EB_PANEL_H
#define EB_PANEL_H

#include "app.h"
#include "settings.h"
#include "view.h"

#define EB_PANEL_W 440
#define EB_LOGO_SIZE 77         /* About logo: 64 px of the Python version + 20% */
#define EB_PANEL_MARGIN 20      /* DRAWER_M */

enum { EB_PANEL_NONE, EB_PANEL_EXT, EB_PANEL_SETT, EB_PANEL_ABOUT, EB_PANEL_TIMER };     /* the timer panel opens on the left, the others on the right */

/* sections that can be opened (bit = 1 << id) */
enum { EB_SEC_SHAPE, EB_SEC_VARIATION, EB_SEC_TONES, EB_SEC_AWARENESS, EB_SEC_SOUNDSCAPES, EB_SEC_APPEARANCE, EB_SEC_WINDOW,
       EB_SEC_AUDIO, EB_SEC_EXPORT, EB_SEC_POMO_DUR, EB_SEC_POMO_SND, EB_SEC_POMO_PRE, EB_SEC_COUNT };

/* hit kinds of the panel (the same eb_hit as the player; a and b below) */
enum { EB_PH_SECTION = 40,      /* a = EB_SEC_*, or 100 for the Advanced bar */
       EB_PH_OPT,               /* a = EB_OPT_*, b = option index */
       EB_PH_SLIDER,            /* a = EB_SL_*; x0..x1 of the hit is the track */
       EB_PH_LOGO,              /* the bear of the About page (easter egg) */
       EB_PH_CLOCK,             /* the time cue clock (click to type) */
       EB_PH_CUE_PLAY, EB_PH_CUE_ADD /* a = minutes, 0 = reset */, EB_PH_QUIT, EB_PH_LOG, EB_PH_COPY };

enum { EB_OPT_FOCUS_W, EB_OPT_SPREAD, EB_OPT_PITCH, EB_OPT_CYCLE, EB_OPT_CYCLE_EVERY, EB_OPT_ANIM_ON, EB_OPT_ANIM_PAT, EB_OPT_ANIM_DEPTH,
       EB_OPT_ANIM_COUNT, EB_OPT_ANIM_SPEED, EB_OPT_ANIM_DIR, EB_OPT_BIN_ON, EB_OPT_BIN_PRESET, EB_OPT_CUE_SOUND, EB_OPT_SW_ON,
       EB_OPT_RH_ON, EB_OPT_RH_PAT, EB_OPT_THEME, EB_OPT_AUTOSTART, EB_OPT_TRAY, EB_OPT_TOPMOST, EB_OPT_FADE, EB_OPT_MEDIA,
       EB_OPT_DUCK, EB_OPT_AWAKE, EB_OPT_WIND, EB_OPT_HOTKEY, EB_OPT_EXPORT_MIN, EB_OPT_EXPORT_GO, EB_OPT_DEBUG, EB_OPT_PAUSE_DEV,
       EB_OPT_POMO_ON,          /* the tick box at the top of the timer panel; b = the value to set */
       EB_OPT_POMO_AUTO, EB_OPT_POMO_NUMBERS, EB_OPT_POMO_SOUND, EB_OPT_POMO_REPEAT,
       EB_OPT_POMO_ACT,         /* buttons, b: 0 start/pause, 1 skip, 2 reset, 3 durations back to default */
       EB_OPT_POMO_STEP,        /* b = field * 2 + (0 minus, 1 plus) */
       EB_OPT_POMO_TYPE,        /* b = field: click the number to type it */
       EB_OPT_POMO_PRESET,      /* b = slot * 2 + (0 load, 1 save) */
       EB_OPT_ABOUT_TOOL };

enum { EB_SL_FOCUS_F, EB_SL_BIN_CARRIER, EB_SL_BIN_BEAT, EB_SL_BIN_LEVEL, EB_SL_SW_DEPTH, EB_SL_SW_PERIOD, EB_SL_RH_RATE,
       EB_SL_RH_DENS, EB_SL_RH_TONE, EB_SL_RH_DECAY, EB_SL_RH_LEVEL, EB_SL_COUNT };

/* What the timer panel shows (filled by the caller from eb_pomo). */
typedef struct {
    int on, running, show_numbers, sound, repeat, auto_next;
    int vals[4];                        /* focus, short break, long break minutes; sessions */
    int phase;                          /* eb_phase of the current phase */
    int index, nphases;                 /* current phase and how many make a cycle */
    int session;                        /* 1-based focus session */
    int permille;                       /* elapsed share of the phase, 0..1000 */
    char clock[16];
    char preset_text[2][32];
} eb_timer_view;

typedef struct {
    const eb_theme *th;
    int kind;                           /* EB_PANEL_* */
    eb_timer_view tm;                   /* the timer panel */
    unsigned open;                      /* bit per EB_SEC_* */
    int advx;                           /* the Advanced options bar is open */
    int main_h;                         /* height of the player: the panel is at least this tall */
    /* values shown */
    double focus_f, focus_slope, spread;
    int cycle, cycle_every, tape_mode;
    eb_anim anim;
    eb_binaural bin; eb_swell sw; eb_rhythm rh;
    int cue_on, cue_secs, chime_kind, playing;
    int theme_light, autostart, tray, topmost, fade, media, duck, awake, wind, hotkey, export_min, debug, pause_dev;
    /* About */
    const char *about_lines[6]; int n_about;
    const char *log_text;               /* the changelog, lines separated by \n */
    int log_scroll;                     /* first line shown in the changelog box */
    const char *version;
    /* animation */
    int growing; double grow_e; int grow_oy;   /* the panel is growing out of its button: only the frame is drawn */
    const eb_fx *fx; int n_fx;          /* press ripples (panel coordinates) */
    const unsigned char *egg;           /* 64x64 RGBA frame of the easter egg drawn over the logo, or NULL */
    /* output */
    eb_hit *hits; int n_hits, max_hits;
} eb_panel_state;

/* Fills what the timer panel shows from the timer state. */
void eb_panel_timer_view(const eb_pomo *p, eb_timer_view *tv);

/* Height the panel needs for this state (>= main_h). */
int eb_panel_height(const eb_text_ops *text, const eb_panel_state *st);
/* Draws the panel on cv (EB_PANEL_W wide, eb_panel_height() tall) and records the hits in st->hits (panel coordinates). */
int eb_panel_draw(eb_canvas *cv, eb_panel_state *st);
/* Applies the opening animation (st->growing, grow_e) over a picture that shows the panel at (ox, oy); total is the panel's height. */
void eb_panel_grow_mask(eb_canvas *cv, const eb_panel_state *st, int ox, int oy, int total);

/* Slider range: value at position t (0..1) and back. */
double eb_slider_value(int id, double t);
double eb_slider_pos(int id, double value);

/* Value an option button sets. */
double eb_opt_value(int opt, int idx);
int eb_opt_count(int opt);

#endif
