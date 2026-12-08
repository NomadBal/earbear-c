/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Colours of the two themes and the helpers of earbear.py (mix, lighter, band colours, preset colours). Pure code. */
#ifndef EB_THEME_H
#define EB_THEME_H

#include <stdint.h>
#include "eb.h"

typedef struct { uint8_t r, g, b; } eb_rgb;

typedef struct {
    eb_rgb bg, panel, panel_hi, line, fg, txt, dim, acc, red, track, toast_info, toast_warn, toast_err, tick, chip, btn,
           btn_ring, icon, icon_on, knob, knob_ring, tip_bg, tip_fg;
    int light;
} eb_theme;

extern const eb_theme EB_THEME_DARK, EB_THEME_LIGHT, EB_THEME_OLED;

eb_rgb eb_mix(eb_rgb a, eb_rgb b, double t);        /* t = 0 gives a, t = 1 gives b (truncated like Python int()) */
eb_rgb eb_lighter(eb_rgb c, double k);
void eb_band_colors(eb_rgb out[EB_BANDS]);           /* one colour per band, red to violet */

#define EB_PRESETS_N 15
extern const char *const EB_PRESET_NAMES[EB_PRESETS_N];   /* Brown .. Voice mask, Sea .. Heartbeat, Fireplace, Sweep */
eb_rgb eb_preset_color(const eb_theme *th, const char *name);
eb_rgb eb_name_color(const char *name);                   /* stable colour of a user preset */

#endif
