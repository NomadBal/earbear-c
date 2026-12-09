/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Software-drawn interface shapes (anti-aliased pills, squircles, discs, icons). Pure code, no Windows headers: the same
 * algorithms as the numpy helpers of the Python EarBear, so the C interface matches it pixel for pixel.
 * Images are RGBA, 8 bits per channel, NOT premultiplied (like the numpy arrays), top row first. */
#ifndef EB_GFX_H
#define EB_GFX_H

#include <stdint.h>
#include "eb.h"

typedef struct {
    int w, h;
    uint8_t *px;            /* w * h * 4 bytes: R G B A */
} eb_img;

typedef struct {
    double rad;             /* radius of the layer, in pixels */
    uint8_t r, g, b;
} eb_layer;

void eb_img_free(eb_img *im);

/* Rounded bar L rows tall and T columns wide (vertical pill). Same as pill_arr(L, T, col). */
eb_img *eb_gfx_pill(int L, int T, uint8_t r, uint8_t g, uint8_t b);

/* Filled squircles (superellipse, n = 4) and discs, outer layer first. Same as sq_arr / disc_arr. */
eb_img *eb_gfx_squircles(int d, const eb_layer *layers, int n);
eb_img *eb_gfx_discs(int d, const eb_layer *layers, int n);

/* Trash can icon, d x d pixels, 4x4 supersampling. Same as trash_arr(d, col). */
eb_img *eb_gfx_trash(int d, uint8_t r, uint8_t g, uint8_t b);

/* Squircle panel with an outline; the first header_h rows use the `top` fill. Same as frame_arr. */
eb_img *eb_gfx_frame(int w, int h, double r, double bt, const uint8_t line[3], const uint8_t top[3], const uint8_t body[3], int header_h);

typedef struct { uint8_t chip[3], line[3], acc[3]; } eb_chip_pal;

/* Squircle button (chip). color: solid border colour or NULL; rainbow: 10 band colours (spectrum gradient) or NULL.
 * Same as chip_arr. */
eb_img *eb_gfx_chip(int w, int h, double r, double bt, int sel, const uint8_t *color, const uint8_t (*rainbow)[3], const eb_chip_pal *pal);

/* Vector icon (4x4 supersampling): play stop pause reset down up wave tune mini gear power back chev_r chev_d check timer skip.
 * Returns NULL for an unknown name. Same as icon_arr. */
eb_img *eb_gfx_icon(const char *kind, int d, uint8_t r, uint8_t g, uint8_t b);

/* Progress dial for the Pomodoro timer: a ring `thick` px wide filling a d x d image; the whole ring is drawn in `track`, and the part
 * from 12 o'clock clockwise for frac (0..1, NaN = 0) in `fill`. 4x4 supersampling. */
eb_img *eb_gfx_dial(int d, double thick, double frac, const uint8_t track[3], const uint8_t fill[3]);

/* Row of seven-segment glyphs (digits and colon), height h. Same as lcd_arr. */
eb_img *eb_gfx_lcd(const char *text, int h, const uint8_t lit[3], const uint8_t ghost[3]);

/* Knob pressed under a finger: p0 = 2 (round) or 4 (squircle), t from 0 to 1. Same as squash_arr. */
/* Outline of a w x h control, `grow` px larger on every side, with the given opacity (ripple_arr). */
eb_img *eb_gfx_ripple(int w, int h, int grow, double bt, const uint8_t col[3], double alpha, double r);
eb_img *eb_gfx_squash(int d, const eb_layer *layers, int n, double p0, double t);

#endif
