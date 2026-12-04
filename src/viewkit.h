/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Drawing kit shared by view.c (the player) and panel.c (the side panel): the context, buttons, chips, frames and the hit recorder.
 * Pure code. Every drawing function can run "dry" (cv == NULL): it then only measures and returns the sizes. */
#ifndef EB_VIEWKIT_H
#define EB_VIEWKIT_H

#include <math.h>
#include "view.h"

typedef struct {
    eb_canvas *cv;                  /* NULL while only measuring */
    eb_canvas *meas;                /* canvas used for text metrics */
    const eb_theme *th;
} ctx;

typedef struct { eb_hit *hits; int n, max; } eb_vk_rec;
extern eb_vk_rec eb_vk;             /* hits are recorded here by the drawing in progress */

typedef struct {
    const char *text;
    int state;                      /* 0 normal, 1 selected, 2 plain label */
    int has_color; eb_rgb color;
    int rainbow, trash;
    int hk, ha, hb;                 /* hit: kind + 1 (0 = none), a, b */
    const char *tip;
} chip;

static inline int dry(const ctx *c) { return c->cv == NULL; }
static inline int rnd(double v) { return (int)nearbyint(v); }

eb_hit *vk_hit(int x0, int y0, int x1, int y1, int kind, int a, int b, const char *tip);
void vk_pill(const ctx *c, double L, double T, eb_rgb col, int horizontal, double x, double y);
void vk_button(const ctx *c, double x, double y, const char *kind, int active, double r, int primary);
void vk_button_hit(double x, double y, double r, int id, const char *tip);
/* size: 0 normal (28 px), 1 compact, 2 large (the preset chips). Returns the y below the last row. */
int vk_chips(const ctx *c, double x, double y, double w, const chip *items, int n, int size);
void vk_frame(const ctx *c, double cx, double cy, int w, int h, double r, eb_rgb line, eb_rgb top, eb_rgb body, int header);
void vk_frame_bt(const ctx *c, double cx, double cy, int w, int h, double r, double bt, eb_rgb line, eb_rgb top, eb_rgb body, int header);
eb_rgb *vk_rainbow(void);
void vk_ripples(const ctx *c, const eb_fx *fx, int n, int dx, int dy);

#endif
