/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Text backend of the canvas on Windows: GDI fonts (Segoe UI Variable Text, else Segoe UI; Consolas for the changelog)
 * drawing straight into the device context that holds the canvas pixels. */
#ifndef EB_WIN_TEXT_H
#define EB_WIN_TEXT_H

#include <windows.h>
#include "canvas.h"

typedef struct {
    HDC dc;                         /* memory DC with the DIB section of the canvas selected */
    HFONT font[EB_FONTS];
    TEXTMETRICW tm[EB_FONTS];
    eb_text_ops ops;
} eb_win_text;

/* px_scale = 1.0 at 100% display scale. Returns 0 on success. */
int eb_win_text_init(eb_win_text *t, HDC dc, double px_scale);
void eb_win_text_free(eb_win_text *t);
int eb_win_text_measure(eb_win_text *t, int font, const char *utf8);       /* width in pixels */

#endif
