/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include "canvas.h"

eb_canvas *eb_cv_new(int w, int h, const eb_text_ops *text)
{
    eb_canvas *cv;
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
        return NULL;
    cv = (eb_canvas *)calloc(1, sizeof *cv);
    if (!cv)
        return NULL;
    cv->bgra = (uint8_t *)calloc((size_t)w * (size_t)h, 4);
    if (!cv->bgra) {
        free(cv);
        return NULL;
    }
    cv->w = w;
    cv->h = h;
    cv->text = text;
    cv->owns = 1;
    return cv;
}

eb_canvas *eb_cv_attach(int w, int h, uint8_t *bgra, const eb_text_ops *text)
{
    eb_canvas *cv;
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || !bgra)
        return NULL;
    cv = (eb_canvas *)calloc(1, sizeof *cv);
    if (!cv)
        return NULL;
    cv->w = w;
    cv->h = h;
    cv->bgra = bgra;
    cv->text = text;
    return cv;
}

void eb_cv_free(eb_canvas *cv)
{
    if (cv) {
        if (cv->owns)
            free(cv->bgra);
        free(cv);
    }
}

static void put(eb_canvas *cv, int x, int y, eb_rgb c)
{
    uint8_t *p;
    if (x < 0 || y < 0 || x >= cv->w || y >= cv->h)
        return;
    p = cv->bgra + ((size_t)y * cv->w + x) * 4;
    p[0] = c.b; p[1] = c.g; p[2] = c.r; p[3] = 255;
}

void eb_cv_fill(eb_canvas *cv, eb_rgb c)
{
    int x, y;
    for (y = 0; y < cv->h; y++)
        for (x = 0; x < cv->w; x++)
            put(cv, x, y, c);
}

/* Pillow's integer blend: (dst * (255 - a) + src * a + 128), then a division by 255 with two shifts */
static uint8_t blend(int dst, int src, int a)
{
    int t = dst * (255 - a) + src * a + 128;
    return (uint8_t)(((t >> 8) + t) >> 8);
}

void eb_cv_shade(eb_canvas *cv, eb_rgb c, int alpha)
{
    size_t i, n = (size_t)cv->w * cv->h;
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;
    for (i = 0; i < n; i++) {
        uint8_t *p = cv->bgra + i * 4;
        p[0] = blend(p[0], c.b, alpha); p[1] = blend(p[1], c.g, alpha); p[2] = blend(p[2], c.r, alpha);
    }
}

static void paste(eb_canvas *cv, const eb_img *im, int x0, int y0)
{
    int x, y;
    if (!im)
        return;
    for (y = 0; y < im->h; y++) {
        int cy = y0 + y;
        if (cy < 0 || cy >= cv->h)
            continue;
        for (x = 0; x < im->w; x++) {
            int cx = x0 + x;
            const uint8_t *s = im->px + ((size_t)y * im->w + x) * 4;
            uint8_t *d;
            if (cx < 0 || cx >= cv->w || s[3] == 0)
                continue;
            d = cv->bgra + ((size_t)cy * cv->w + cx) * 4;
            d[0] = blend(d[0], s[2], s[3]);
            d[1] = blend(d[1], s[1], s[3]);
            d[2] = blend(d[2], s[0], s[3]);
            d[3] = 255;
        }
    }
}

void eb_cv_image_center(eb_canvas *cv, const eb_img *im, double x, double y)
{
    if (im)
        paste(cv, im, (int)floor(x + 0.5) - im->w / 2, (int)floor(y + 0.5) - im->h / 2);
}

void eb_cv_image_nw(eb_canvas *cv, const eb_img *im, double x, double y)
{
    paste(cv, im, (int)x, (int)y);
}

void eb_cv_image_center_free(eb_canvas *cv, eb_img *im, double x, double y)
{
    eb_cv_image_center(cv, im, x, y);
    eb_img_free(im);
}

void eb_cv_image_nw_free(eb_canvas *cv, eb_img *im, double x, double y)
{
    eb_cv_image_nw(cv, im, x, y);
    eb_img_free(im);
}

void eb_cv_hline(eb_canvas *cv, int x0, int x1, int y, eb_rgb c)
{
    int x;
    for (x = x0; x < x1; x++)
        put(cv, x, y, c);
}

void eb_cv_vline(eb_canvas *cv, int x, int y0, int y1, eb_rgb c)
{
    int y;
    for (y = y0; y < y1; y++)
        put(cv, x, y, c);
}

void eb_cv_rect(eb_canvas *cv, int x0, int y0, int x1, int y1, eb_rgb fill, eb_rgb outline)
{
    int x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
            put(cv, x, y, (x == x0 || x == x1 || y == y0 || y == y1) ? outline : fill);
}

int eb_cv_measure(eb_canvas *cv, int font, const char *s)
{
    return cv->text && cv->text->measure ? cv->text->measure(cv->text->ctx, font, s) : 0;
}

void eb_cv_text(eb_canvas *cv, double x, double y, const char *s, int font, eb_rgb c, int anchor)
{
    int w, lh;
    if (!cv->text || !cv->text->draw || !s || !s[0])
        return;
    w = cv->text->measure(cv->text->ctx, font, s);
    lh = cv->text->line_height(cv->text->ctx, font);
    if (anchor == EB_ANCHOR_E)
        x -= w;
    else if (anchor == EB_ANCHOR_C)
        x -= w / 2.0;
    cv->text->draw(cv->text->ctx, cv, font, (int)floor(x + 0.5), (int)floor(y - lh / 2.0 + 0.5), s, c);
}
