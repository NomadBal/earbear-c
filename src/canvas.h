/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Software canvas: a 32-bit BGRA pixel buffer (top row first, the layout of a Windows DIB section) with the drawing
 * calls the interface needs. Images are blended with the same integer formula as Pillow, so the output can be compared
 * with the mockups. Text is delegated to a backend (GDI on Windows), because it needs the system font. Pure code. */
#ifndef EB_CANVAS_H
#define EB_CANVAS_H

#include <stdint.h>
#include "gfx.h"
#include "theme.h"

enum { EB_FONT_TITLE, EB_FONT_HEAD, EB_FONT_ITEM, EB_FONT_SMALL, EB_FONT_TINY, EB_FONT_BTN, EB_FONT_VAL, EB_FONT_BIG,
       EB_FONT_MONO, EB_FONTS };
enum { EB_ANCHOR_W, EB_ANCHOR_E, EB_ANCHOR_C };     /* text anchor: left, right, centre; always vertically centred */

typedef struct eb_canvas eb_canvas;

typedef struct {
    void *ctx;
    int (*measure)(void *ctx, int font, const char *utf8);     /* width in pixels */
    int (*line_height)(void *ctx, int font);                   /* height of one text line */
    void (*draw)(void *ctx, eb_canvas *cv, int font, int x, int top, const char *utf8, eb_rgb col);   /* left edge, top of the line */
} eb_text_ops;

struct eb_canvas {
    int w, h;
    uint8_t *bgra;
    const eb_text_ops *text;
    int owns;
};

eb_canvas *eb_cv_new(int w, int h, const eb_text_ops *text);
/* Canvas over memory owned by somebody else (for example the bits of a DIB section); eb_cv_free does not free it. */
eb_canvas *eb_cv_attach(int w, int h, uint8_t *bgra, const eb_text_ops *text);
void eb_cv_free(eb_canvas *cv);
void eb_cv_fill(eb_canvas *cv, eb_rgb c);

/* Image placement as Tk does it: centred (the centre is rounded half up, then x0 = centre - w/2) or top-left. */
void eb_cv_image_center(eb_canvas *cv, const eb_img *im, double x, double y);
void eb_cv_image_nw(eb_canvas *cv, const eb_img *im, double x, double y);

void eb_cv_hline(eb_canvas *cv, int x0, int x1, int y, eb_rgb c);        /* pixels x0 .. x1-1 */
void eb_cv_vline(eb_canvas *cv, int x, int y0, int y1, eb_rgb c);        /* pixels y0 .. y1-1 */
/* Tints the whole canvas towards colour c (alpha 0..255): used to dim the window behind a dialog. */
void eb_cv_shade(eb_canvas *cv, eb_rgb c, int alpha);
void eb_cv_rect(eb_canvas *cv, int x0, int y0, int x1, int y1, eb_rgb fill, eb_rgb outline);   /* inclusive corners */

int eb_cv_measure(eb_canvas *cv, int font, const char *s);
void eb_cv_text(eb_canvas *cv, double x, double y, const char *s, int font, eb_rgb c, int anchor);

/* Takes ownership of nothing: draws the image then frees it (the interface builds shapes on the fly). */
void eb_cv_image_center_free(eb_canvas *cv, eb_img *im, double x, double y);
void eb_cv_image_nw_free(eb_canvas *cv, eb_img *im, double x, double y);

#endif
