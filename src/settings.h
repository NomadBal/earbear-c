/* SPDX-License-Identifier: GPL-3.0-or-later */
/* settings.ini: plain "key=value" text. Unknown keys are ignored, values are clamped, CRLF and a missing or damaged file are
 * accepted (the defaults stay). Pure code: reading and writing the file is up to the caller. */
#ifndef EB_SETTINGS_H
#define EB_SETTINGS_H

#include <stddef.h>
#include "app.h"
#include "pomo.h"

typedef struct {
    int light;                      /* 0 dark, 1 light: the theme in use (set from theme_mode and the Windows setting) */
    int theme_mode;                 /* 0 dark, 1 light, 2 auto (follow Windows) */
    int autostart;                  /* start with Windows (the Run key is written by the shell, this is the last choice) */
    int debug;                      /* extra lines in the log */
    int pause_dev;                  /* pause when the output device changes, instead of moving to the new one */
    unsigned open;                  /* panel sections that are open (bit per EB_SEC_*) */
    int advx;                       /* Advanced options bar open */
    int topmost;                    /* 0 off, 1 on, 2 only in the compact view */
    int tray;                       /* tray icon */
    int media_keys;                 /* play/pause media keys and headset buttons */
    int awake;                      /* while playing: 0 allow sleep, 1 keep the system awake, 2 keep the screen on too */
    int hotkey;                     /* 0 none, 1 N, 2 P, 3 Space: Ctrl+Alt+<key> */
    int export_min;                 /* 5, 10 or 30 */
    int win_x, win_y, has_pos;      /* last position of the full window */
    int mini_x, mini_y, has_mini;   /* last position of the compact view: each view keeps its own place */
    eb_pomo pomo;                   /* the Pomodoro timer: its settings and its running state */
} eb_prefs;

void eb_prefs_default(eb_prefs *p);
/* Applies the text over the current values of a and p. */
void eb_settings_parse(const char *text, size_t len, eb_app *a, eb_prefs *p);
/* Writes the settings into buf (NUL terminated); returns the length, or 0 if cap is too small. */
size_t eb_settings_format(const eb_app *a, const eb_prefs *p, char *buf, size_t cap);

#endif
