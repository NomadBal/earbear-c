/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Software-drawn interface shapes. See gfx.h. Formulas follow earbear.py (pill_arr, sq_arr, disc_arr, trash_arr). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"

#define MAX_DIM 4096    /* sanity limit: nothing in the interface is larger */

static eb_img *img_new(int w, int h)
{
    eb_img *im;
    if (w <= 0 || h <= 0 || w > MAX_DIM || h > MAX_DIM)
        return NULL;
    im = (eb_img *)calloc(1, sizeof *im);
    if (!im)
        return NULL;
    im->px = (uint8_t *)calloc((size_t)w * (size_t)h, 4);
    if (!im->px) {
        free(im);
        return NULL;
    }
    im->w = w;
    im->h = h;
    return im;
}

void eb_img_free(eb_img *im)
{
    if (im) {
        free(im->px);
        free(im);
    }
}

static double clamp01(double v)
{
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

eb_img *eb_gfx_pill(int L, int T, uint8_t r, uint8_t g, uint8_t b)
{
    eb_img *im = img_new(T, L);     /* L rows, T columns */
    int x, y;
    if (!im)
        return NULL;
    for (y = 0; y < L; y++) {
        for (x = 0; x < T; x++) {
            double dx = fabs(x - (T - 1) / 2.0);
            double dy = fabs(y - (L - 1) / 2.0) - ((L - 1) / 2.0 - (T - 1) / 2.0);
            double cov;
            uint8_t *p = im->px + ((size_t)y * T + x) * 4;
            if (dy < 0.0)
                dy = 0.0;
            cov = clamp01(T / 2.0 - hypot(dx, dy) + 0.5);
            p[0] = r; p[1] = g; p[2] = b;
            p[3] = (uint8_t)(cov * 255.0);
        }
    }
    return im;
}

/* shared by squircles (norm 4) and discs (norm 2) */
static eb_img *layered(int d, const eb_layer *layers, int n, int squircle)
{
    eb_img *im = img_new(d, d);
    int x, y, i;
    if (!im)
        return NULL;
    if (n < 0 || (n > 0 && !layers)) {
        eb_img_free(im);
        return NULL;
    }
    for (y = 0; y < d; y++) {
        for (x = 0; x < d; x++) {
            double ax = fabs(x - (d - 1) / 2.0), ay = fabs(y - (d - 1) / 2.0);
            double rr = squircle ? pow(pow(ax, 4.0) + pow(ay, 4.0), 0.25) : hypot(ax, ay);
            double rgb[3] = {0.0, 0.0, 0.0}, alpha = 0.0;
            uint8_t *p = im->px + ((size_t)y * d + x) * 4;
            for (i = 0; i < n; i++) {
                double cov = clamp01(layers[i].rad - rr + 0.5);
                rgb[0] = rgb[0] * (1.0 - cov) + layers[i].r * cov;
                rgb[1] = rgb[1] * (1.0 - cov) + layers[i].g * cov;
                rgb[2] = rgb[2] * (1.0 - cov) + layers[i].b * cov;
                if (cov > alpha)
                    alpha = cov;
            }
            p[0] = (uint8_t)rgb[0]; p[1] = (uint8_t)rgb[1]; p[2] = (uint8_t)rgb[2];
            p[3] = (uint8_t)(alpha * 255.0);
        }
    }
    return im;
}

eb_img *eb_gfx_squircles(int d, const eb_layer *layers, int n) { return layered(d, layers, n, 1); }
eb_img *eb_gfx_discs(int d, const eb_layer *layers, int n) { return layered(d, layers, n, 0); }

eb_img *eb_gfx_trash(int d, uint8_t r, uint8_t g, uint8_t b)
{
    const int k = 4;
    int n = d * k, x, y, sx, sy;
    eb_img *im = img_new(d, d);
    if (!im)
        return NULL;
    for (y = 0; y < d; y++) {
        for (x = 0; x < d; x++) {
            int hit = 0;
            double cov;
            uint8_t *p = im->px + ((size_t)y * d + x) * 4;
            for (sy = 0; sy < k; sy++) {
                for (sx = 0; sx < k; sx++) {
                    double yy = ((y * k + sy) + 0.5) / n * 16.0;
                    double xx = ((x * k + sx) + 0.5) / n * 16.0;
                    int m = (yy >= 3.2 && yy <= 4.6 && xx >= 2.2 && xx <= 13.8)
                         || (yy >= 1.8 && yy <= 3.2 && xx >= 5.8 && xx <= 10.2);
                    int body = yy >= 5.4 && yy <= 14.6 && xx >= 3.4 + 0.05 * (yy - 5.4) && xx <= 12.6 - 0.05 * (yy - 5.4);
                    int slots = (fabs(xx - 6.3) < 0.55 || fabs(xx - 9.7) < 0.55) && yy >= 7.2 && yy <= 12.8;
                    if (m || (body && !slots))
                        hit++;
                }
            }
            cov = hit / (double)(k * k);
            p[0] = r; p[1] = g; p[2] = b;
            p[3] = (uint8_t)(cov * 255.0);
        }
    }
    return im;
}

/* ------------------------------------------------------------------------------------------------------------------ */
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double dmin(double a, double b) { return a < b ? a : b; }
static double dmax(double a, double b) { return a > b ? a : b; }

/* signed distance to a squircle-cornered rectangle, negative inside (squircle_sdf in earbear.py) */
static double sdf_at(int x, int y, int w, int h, double r)
{
    double xx = x + 0.5, yy = y + 0.5;
    double dx = fabs(xx - w / 2.0) - (w / 2.0 - r);
    double dy = fabs(yy - h / 2.0) - (h / 2.0 - r);
    double qx = dmax(dx, 0.0), qy = dmax(dy, 0.0);
    return pow(pow(qx, 4.0) + pow(qy, 4.0), 0.25) - r + dmin(dmax(dx, dy), 0.0);
}

static double ring_of(double sdf, double bt) { return clamp01(0.5 - sdf) - clamp01(0.5 - (sdf + bt)); }
static double inner_of(double sdf, double bt) { return clamp01(0.5 - (sdf + bt)); }

static void put_px(eb_img *im, int x, int y, double r, double g, double b, double a)
{
    uint8_t *p = im->px + ((size_t)y * im->w + x) * 4;
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
    p[3] = (uint8_t)(a * 255.0);
}

eb_img *eb_gfx_ripple(int w, int h, int grow, double bt, const uint8_t col[3], double alpha, double r)
{
    int W = w + 2 * grow, H = h + 2 * grow, x, y;
    eb_img *im = img_new(W, H);
    if (!im)
        return NULL;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            double ring = ring_of(sdf_at(x, y, W, H, r + grow), bt);
            uint8_t *p = im->px + ((size_t)y * W + x) * 4;
            p[0] = col[0]; p[1] = col[1]; p[2] = col[2];
            p[3] = (uint8_t)(ring * alpha * 255.0);                /* truncated, like astype(uint8) */
        }
    return im;
}

static eb_img *frame_raw(int w, int h, double r, double bt, const uint8_t line[3], const uint8_t top[3], const uint8_t body[3], int header_h)
{
    eb_img *im = img_new(w, h);
    int x, y, k;
    if (!im)
        return NULL;
    r = dmin(r, dmin(w / 2.0, h / 2.0));
    for (y = 0; y < h; y++) {
        const uint8_t *fill = y < header_h ? top : body;
        for (x = 0; x < w; x++) {
            double sdf = sdf_at(x, y, w, h, r), ring = ring_of(sdf, bt), inner = inner_of(sdf, bt);
            double a = ring + (1.0 - ring) * inner, c[3];
            double den = dmax(a, 1e-6);
            for (k = 0; k < 3; k++)
                c[k] = (ring * line[k] + ((1.0 - ring) * inner) * fill[k]) / den;
            put_px(im, x, y, c[0], c[1], c[2], a);
        }
    }
    return im;
}

eb_img *eb_gfx_chip(int w, int h, double r, double bt, int sel, const uint8_t *color, const uint8_t (*rainbow)[3], const eb_chip_pal *pal)
{
    eb_img *im = img_new(w, h);
    int x, y, k, j;
    double xs[10], tint[3], fa, fill[3], base[3];
    if (!im)
        return NULL;
    if (!pal) {
        eb_img_free(im);
        return NULL;
    }
    r = dmin(r, dmin(w / 2.0, h / 2.0));
    if (rainbow) {
        double step = (0.95 - 0.05) / 9.0;
        for (j = 0; j < 10; j++)
            xs[j] = 0.05 + j * step;
        xs[9] = 0.95;
        for (k = 0; k < 3; k++)
            tint[k] = rainbow[6][k];
    } else if (color) {
        for (k = 0; k < 3; k++)
            tint[k] = color[k];
    } else {
        for (k = 0; k < 3; k++)
            tint[k] = pal->acc[k];
    }
    for (k = 0; k < 3; k++) {
        base[k] = sel ? pal->acc[k] : pal->line[k];
        fill[k] = sel ? tint[k] : pal->chip[k];
    }
    fa = sel ? 0.22 : 0.85;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double sdf = sdf_at(x, y, w, h, r), ring = ring_of(sdf, bt), inner = inner_of(sdf, bt);
            double a = ring + (1.0 - ring) * inner * fa, col[3], c[3], den = dmax(a, 1e-6);
            if (rainbow) {
                double xn = (x + 0.5) / w;
                for (k = 0; k < 3; k++) {
                    if (xn <= xs[0]) {
                        col[k] = rainbow[0][k];
                    } else if (xn >= xs[9]) {
                        col[k] = rainbow[9][k];
                    } else {
                        for (j = 0; j < 8 && xn >= xs[j + 1]; j++)
                            ;
                        col[k] = ((double)rainbow[j + 1][k] - rainbow[j][k]) / (xs[j + 1] - xs[j]) * (xn - xs[j]) + rainbow[j][k];
                    }
                }
            } else if (color) {
                for (k = 0; k < 3; k++)
                    col[k] = color[k];
            } else {
                for (k = 0; k < 3; k++)
                    col[k] = base[k];
            }
            for (k = 0; k < 3; k++) {
                if (sel)
                    col[k] = col[k] + (255.0 - col[k]) * 0.2;
                c[k] = (ring * col[k] + ((1.0 - ring) * inner * fa) * fill[k]) / den;
            }
            put_px(im, x, y, c[0], c[1], c[2], a);
        }
    }
    return im;
}

/* ---- icons: shapes in the unit square, 4x4 supersampling ---- */
typedef struct { int n; uint8_t *m; } mask;

/* Every shape is a yes/no question asked at the centre of each sample; m_fill walks the samples once for all of them. */
typedef int (*inside_fn)(double X, double Y, const double *a);

static void m_fill(mask *k, inside_fn in, const double *a)
{
    int i, j;
    for (j = 0; j < k->n; j++)
        for (i = 0; i < k->n; i++)
            if (in((i + 0.5) / k->n, (j + 0.5) / k->n, a))
                k->m[(size_t)j * k->n + i] = 1;
}

/* a = ax, ay, bx, by, w: a line with round ends */
static int in_cap(double X, double Y, const double *a)
{
    double vx = a[2] - a[0], vy = a[3] - a[1];
    double t = ((X - a[0]) * vx + (Y - a[1]) * vy) / (vx * vx + vy * vy + 1e-12);
    t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
    return hypot(X - a[0] - t * vx, Y - a[1] - t * vy) <= a[4] / 2.0;
}

/* a = cx, cy, r */
static int in_disc(double X, double Y, const double *a) { return hypot(X - a[0], Y - a[1]) <= a[2]; }

/* a = cx, cy, r, w, a0, a1 (degrees): an arc of a ring, or the whole ring when it spans 360 */
static int in_ring(double X, double Y, const double *a)
{
    int ok = fabs(hypot(X - a[0], Y - a[1]) - a[2]) <= a[3] / 2.0;
    if (ok && a[5] - a[4] < 360.0) {
        double ang = fmod(atan2(Y - a[1], X - a[0]) * (180.0 / M_PI), 360.0);
        if (ang < 0.0)
            ang += 360.0;
        ok = ang >= a[4] && ang <= a[5];
    }
    return ok;
}

/* a = px, py, qx, qy, sx, sy */
static int in_tri(double X, double Y, const double *a)
{
    double d1 = (X - a[2]) * (a[1] - a[3]) - (a[0] - a[2]) * (Y - a[3]);
    double d2 = (X - a[4]) * (a[3] - a[5]) - (a[2] - a[4]) * (Y - a[5]);
    double d3 = (X - a[0]) * (a[5] - a[1]) - (a[4] - a[0]) * (Y - a[1]);
    int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

/* a = x0, x1, y0, y1, inclusive: a box (inclusive: centred on the middle, x1 and y1 are half-sizes) */
static int in_box(double X, double Y, const double *a)
{
    return a[4] != 0.0 ? (fabs(X - 0.5) <= a[1] && fabs(Y - 0.5) <= a[3]) : (X > a[0] && X < a[1] && Y > a[2] && Y < a[3]);
}

static void m_cap(mask *k, double ax, double ay, double bx, double by, double w) { const double a[] = {ax, ay, bx, by, w}; m_fill(k, in_cap, a); }
static void m_disc(mask *k, double cx, double cy, double r) { const double a[] = {cx, cy, r}; m_fill(k, in_disc, a); }
static void m_ring(mask *k, double cx, double cy, double r, double w, double a0, double a1) { const double a[] = {cx, cy, r, w, a0, a1}; m_fill(k, in_ring, a); }
static void m_tri(mask *k, const double p[2], const double q[2], const double s[2]) { const double a[] = {p[0], p[1], q[0], q[1], s[0], s[1]}; m_fill(k, in_tri, a); }
static void m_box(mask *k, double x0, double x1, double y0, double y1, int inclusive) { const double a[] = {x0, x1, y0, y1, (double)inclusive}; m_fill(k, in_box, a); }

eb_img *eb_gfx_icon(const char *kind, int d, uint8_t r, uint8_t g, uint8_t b)
{
    const int ss = 4;
    mask k;
    eb_img *im;
    int x, y, sx, sy, i;
    if (!kind || d <= 0 || d > MAX_DIM / ss)
        return NULL;
    k.n = d * ss;
    k.m = (uint8_t *)calloc((size_t)k.n * (size_t)k.n, 1);
    if (!k.m)
        return NULL;
    if (!strcmp(kind, "play")) {
        double p[2] = {.33, .2}, q[2] = {.33, .8}, s[2] = {.8, .5};
        m_tri(&k, p, q, s);
    } else if (!strcmp(kind, "stop")) {
        m_box(&k, 0, 0.2, 0, 0.2, 1);
    } else if (!strcmp(kind, "pause")) {
        m_cap(&k, .36, .22, .36, .78, .17);
        m_cap(&k, .64, .22, .64, .78, .17);
    } else if (!strcmp(kind, "reset")) {
        double a = 25.0 * M_PI / 180.0;
        double px_ = .5 + .27 * cos(a), py_ = .52 + .27 * sin(a), dx = sin(a), dy = -cos(a);
        double p[2], q[2], s[2];
        m_ring(&k, .5, .52, .27, .1, 25, 305);
        p[0] = px_ + .13 * cos(a); p[1] = py_ + .13 * sin(a);
        q[0] = px_ - .13 * cos(a); q[1] = py_ - .13 * sin(a);
        s[0] = px_ + .2 * dx; s[1] = py_ + .2 * dy;
        m_tri(&k, p, q, s);
    } else if (!strcmp(kind, "down") || !strcmp(kind, "up")) {
        double y0 = kind[0] == 'd' ? .38 : .64, y1 = kind[0] == 'd' ? .64 : .38;
        m_cap(&k, .26, y0, .5, y1, .11);
        m_cap(&k, .5, y1, .74, y0, .11);
    } else if (!strcmp(kind, "wave")) {
        double pts[29][2];
        for (i = 0; i < 29; i++) {
            pts[i][0] = .13 + .74 * i / 28;
            pts[i][1] = .5 + .2 * sin(2 * M_PI * 1.5 * i / 28);
        }
        for (i = 0; i < 28; i++)
            m_cap(&k, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], .1);
    } else if (!strcmp(kind, "tune")) {
        m_cap(&k, .18, .3, .82, .3, .07);
        m_cap(&k, .18, .5, .82, .5, .07);
        m_cap(&k, .18, .7, .82, .7, .07);
        m_disc(&k, .35, .3, .1);
        m_disc(&k, .65, .5, .1);
        m_disc(&k, .46, .7, .1);
    } else if (!strcmp(kind, "mini")) {
        m_cap(&k, .2, .28, .8, .28, .075);
        m_cap(&k, .8, .28, .8, .72, .075);
        m_cap(&k, .8, .72, .2, .72, .075);
        m_cap(&k, .2, .72, .2, .28, .075);
        m_box(&k, .46, .72, .46, .64, 0);
    } else if (!strcmp(kind, "gear")) {
        m_ring(&k, .5, .5, .2, .13, 0, 360);
        for (i = 0; i < 8; i++) {
            double a = (45.0 * i) * M_PI / 180.0;
            m_cap(&k, .5 + .26 * cos(a), .5 + .26 * sin(a), .5 + .37 * cos(a), .5 + .37 * sin(a), .13);
        }
    } else if (!strcmp(kind, "power")) {
        m_ring(&k, .5, .57, .27, .1, 0, 232);
        m_ring(&k, .5, .57, .27, .1, 308, 360);
        m_cap(&k, .5, .16, .5, .5, .1);
    } else if (!strcmp(kind, "back")) {
        m_cap(&k, .62, .24, .38, .5, .11);
        m_cap(&k, .38, .5, .62, .76, .11);
    } else if (!strcmp(kind, "chev_r")) {
        m_cap(&k, .38, .26, .62, .5, .11);
        m_cap(&k, .62, .5, .38, .74, .11);
    } else if (!strcmp(kind, "chev_d")) {
        m_cap(&k, .26, .38, .5, .62, .11);
        m_cap(&k, .5, .62, .74, .38, .11);
    } else if (!strcmp(kind, "timer")) {          /* a stopwatch: ring, button on top, hand */
        m_ring(&k, .5, .57, .3, .1, 0, 360);
        m_cap(&k, .4, .1, .6, .1, .09);
        m_cap(&k, .5, .57, .5, .37, .09);
        m_cap(&k, .5, .57, .62, .63, .09);
    } else if (!strcmp(kind, "skip")) {           /* next phase: a triangle and a bar */
        double p[2] = {.26, .22}, q[2] = {.26, .78}, s[2] = {.68, .5};
        m_tri(&k, p, q, s);
        m_cap(&k, .76, .22, .76, .78, .11);
    } else if (!strcmp(kind, "check")) {
        m_cap(&k, .22, .52, .42, .72, .14);
        m_cap(&k, .42, .72, .8, .3, .14);
    } else if (strcmp(kind, "none")) {
        free(k.m);
        return NULL;
    }
    im = img_new(d, d);
    if (!im) {
        free(k.m);
        return NULL;
    }
    for (y = 0; y < d; y++) {
        for (x = 0; x < d; x++) {
            int hit = 0;
            uint8_t *p = im->px + ((size_t)y * d + x) * 4;
            for (sy = 0; sy < ss; sy++)
                for (sx = 0; sx < ss; sx++)
                    hit += k.m[(size_t)(y * ss + sy) * k.n + x * ss + sx];
            p[0] = r; p[1] = g; p[2] = b;
            p[3] = (uint8_t)(hit / (double)(ss * ss) * 255.0);
        }
    }
    free(k.m);
    return im;
}

/* ---- progress dial ---- */
eb_img *eb_gfx_dial(int d, double thick, double frac, const uint8_t track[3], const uint8_t fill[3])
{
    const int ss = 4;
    eb_img *im = img_new(d, d);
    int x, y, sx, sy;
    double c = d / 2.0, ro = d / 2.0 - 0.5, ri = ro - thick;
    if (!im)
        return NULL;
    frac = frac != frac ? 0.0 : (frac < 0.0 ? 0.0 : (frac > 1.0 ? 1.0 : frac));
    for (y = 0; y < d; y++) {
        for (x = 0; x < d; x++) {
            int nt = 0, nf = 0;
            uint8_t *p = im->px + ((size_t)y * d + x) * 4;
            double cd = hypot(x + 0.5 - c, y + 0.5 - c);
            if (cd > ro + 1.0 || cd < ri - 1.0)
                continue;                                   /* well off the ring: nothing to sample */
            for (sy = 0; sy < ss; sy++) {
                for (sx = 0; sx < ss; sx++) {
                    double dx = x + (sx + 0.5) / ss - c, dy = y + (sy + 0.5) / ss - c, rr = hypot(dx, dy), a;
                    if (rr > ro || rr < ri)
                        continue;
                    a = atan2(dx, -dy);                     /* 0 at 12 o'clock, growing clockwise */
                    if (a < 0.0)
                        a += 2.0 * M_PI;
                    if (a / (2.0 * M_PI) < frac)
                        nf++;
                    else
                        nt++;
                }
            }
            if (nf + nt > 0) {
                p[0] = (uint8_t)((fill[0] * nf + track[0] * nt) / (nf + nt));
                p[1] = (uint8_t)((fill[1] * nf + track[1] * nt) / (nf + nt));
                p[2] = (uint8_t)((fill[2] * nf + track[2] * nt) / (nf + nt));
                p[3] = (uint8_t)((nf + nt) * 255 / (ss * ss));
            }
        }
    }
    return im;
}

/* ---- seven-segment display ---- */
static const char *lcd_on(char ch)
{
    switch (ch) {
    case '0': return "abcdef";
    case '1': return "bc";
    case '2': return "abged";
    case '3': return "abgcd";
    case '4': return "fgbc";
    case '5': return "afgcd";
    case '6': return "afgedc";
    case '7': return "abc";
    case '8': return "abcdefg";
    case '9': return "abcdfg";
    default: return "";
    }
}

static int rnd(double v) { return (int)nearbyint(v); }     /* Python round(): halves go to even */

static int lcd_glyph_w(char ch, int h)
{
    int w = rnd((ch == ':' ? 0.42 : 1.0 + 0.14) * (h / 2.0));
    return w < 2 ? 2 : w;
}

/* draws one glyph into dst at column x0 (row stride in pixels = stride) */
static void lcd_glyph(eb_img *dst, int x0, char ch, int h, const uint8_t lit[3], const uint8_t ghost[3])
{
    const int ss = 4;
    const double t = 0.085, slant = 0.14;
    double s = h / 2.0;
    int w = lcd_glyph_w(ch, h), x, y, sx, sy, k;
    const char *on = lcd_on(ch);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int gcnt = 0, lcnt = 0;
            double gc, lc, den, c[3];
            for (sy = 0; sy < ss; sy++) {
                for (sx = 0; sx < ss; sx++) {
                    double Y = ((y * ss + sy) + 0.5) / (s * ss), X = ((x * ss + sx) + 0.5) / (s * ss);
                    int seg[7], any = 0, litany = 0, i;
                    if (ch == ':') {
                        int p = fabs(X - 0.21) <= 0.085 && fabs(Y - 0.62) <= 0.085;
                        int q = fabs(X - 0.21) <= 0.085 && fabs(Y - 1.38) <= 0.085;
                        any = p || q;
                        litany = any;
                    } else {
                        double U = X - slant * (1.0 - Y / 2.0), d;
                        /* a, g, d: horizontal; f, b, e, c: vertical */
                        d = fabs(Y - t);         seg[0] = d <= t && fabs(U - 0.5) <= 0.48 - d;
                        d = fabs(Y - 1.0);       seg[1] = d <= t && fabs(U - 0.5) <= 0.48 - d;
                        d = fabs(Y - (2 - t));   seg[2] = d <= t && fabs(U - 0.5) <= 0.48 - d;
                        d = fabs(U - t);         seg[3] = d <= t && fabs(Y - (1 + t) / 2) <= (1 - t) / 2 - 0.12 - d;
                        d = fabs(U - (1 - t));   seg[4] = d <= t && fabs(Y - (1 + t) / 2) <= (1 - t) / 2 - 0.12 - d;
                        d = fabs(U - t);         seg[5] = d <= t && fabs(Y - (3 - t) / 2) <= (1 - t) / 2 - 0.12 - d;
                        d = fabs(U - (1 - t));   seg[6] = d <= t && fabs(Y - (3 - t) / 2) <= (1 - t) / 2 - 0.12 - d;
                        for (i = 0; i < 7; i++)
                            any |= seg[i];
                        for (i = 0; on[i]; i++) {
                            static const char *names = "agdfbec";   /* index of each segment name in seg[] */
                            const char *pos = strchr(names, on[i]);
                            if (pos && seg[pos - names])
                                litany = 1;
                        }
                    }
                    gcnt += any;
                    lcnt += litany;
                }
            }
            gc = gcnt / (double)(ss * ss);
            lc = lcnt / (double)(ss * ss);
            den = dmax(gc, 1e-6);
            for (k = 0; k < 3; k++)
                c[k] = (lit[k] * lc + ghost[k] * (gc - lc)) / den;
            put_px(dst, x0 + x, y, c[0], c[1], c[2], gc);
        }
    }
}

static eb_img *lcd_raw(const char *text, int h, const uint8_t lit[3], const uint8_t ghost[3])
{
    int gap, total = 0, i, n, x0 = 0;
    eb_img *im;
    if (!text || h <= 0 || h > 512 || !text[0])
        return NULL;
    n = (int)strlen(text);
    if (n > 64)
        return NULL;
    gap = rnd(0.3 * h / 2.0);
    if (gap < 2)
        gap = 2;
    for (i = 0; i < n; i++)
        total += lcd_glyph_w(text[i], h) + (i + 1 < n ? gap : 0);
    im = img_new(total, h);
    if (!im)
        return NULL;
    for (i = 0; i < n; i++) {
        lcd_glyph(im, x0, text[i], h, lit, ghost);
        x0 += lcd_glyph_w(text[i], h) + gap;
    }
    return im;
}

/* ---- squashed knob ---- */
eb_img *eb_gfx_squash(int d, const eb_layer *layers, int n, double p0, double t)
{
    const int ss = 4;
    double sx = 1 + 0.42 * t, sy = 1 - 0.12 * t, p = p0 + (1.5 - p0) * t;
    int w = ((int)ceil(d * sx)) | 1, h = d, x, y, ux, uy, i;
    eb_img *im;
    if (d <= 0 || n < 0 || (n > 0 && !layers) || w > MAX_DIM)
        return NULL;
    im = img_new(w, h);
    if (!im)
        return NULL;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double rgb[3] = {0, 0, 0}, acc = 0.0, c[3];
            int k;
            for (uy = 0; uy < ss; uy++) {
                for (ux = 0; ux < ss; ux++) {
                    double X = fabs(((x * ss + ux) + 0.5) / ss - w / 2.0), Y = fabs(((y * ss + uy) + 0.5) / ss - h / 2.0);
                    int any = 0;
                    for (i = 0; i < n; i++) {
                        double a = layers[i].rad * sx, b = layers[i].rad * sy;
                        if (pow(X / a, p) + pow(Y / b, p) <= 1.0) {
                            any = 1;
                            c[0] = layers[i].r; c[1] = layers[i].g; c[2] = layers[i].b;
                        }
                    }
                    if (any) {              /* later layers overwrite earlier ones, as in the numpy code */
                        rgb[0] += c[0]; rgb[1] += c[1]; rgb[2] += c[2];
                        acc += 1.0;
                    }
                }
            }
            for (k = 0; k < 3; k++) {
                double v = rgb[k] / (ss * ss) / dmax(acc / (ss * ss), 1e-6);
                c[k] = v < 0 ? 0 : (v > 255 ? 255 : v);
            }
            put_px(im, x, y, c[0], c[1], c[2], acc / (ss * ss));
        }
    }
    return im;
}


/* ---- a small memory of finished pictures ----
 * The window is redrawn often and most of it is the same frames and the same digits as the last time; drawing them is the slow part.
 * The memory keeps the last few pictures, keyed by every parameter, and hands out a copy (callers free what they get). */
#define MEMO_N 24
typedef struct { unsigned char key[48]; int klen; eb_img *im; unsigned tick; } memo_slot;
static memo_slot memo[MEMO_N];
static unsigned memo_clock;

static eb_img *memo_get(const unsigned char *key, int klen)
{
    int i;
    for (i = 0; i < MEMO_N; i++)
        if (memo[i].im && memo[i].klen == klen && !memcmp(memo[i].key, key, (size_t)klen)) {
            eb_img *c = img_new(memo[i].im->w, memo[i].im->h);
            if (!c)
                return NULL;
            memcpy(c->px, memo[i].im->px, (size_t)c->w * (size_t)c->h * 4);
            memo[i].tick = ++memo_clock;
            return c;
        }
    return NULL;
}

static void memo_put(const unsigned char *key, int klen, const eb_img *im)
{
    int i, old = 0;
    eb_img *c;
    if (!im || klen > (int)sizeof memo[0].key || (size_t)im->w * (size_t)im->h > 1200000)
        return;
    c = img_new(im->w, im->h);
    if (!c)
        return;
    memcpy(c->px, im->px, (size_t)c->w * (size_t)c->h * 4);
    for (i = 1; i < MEMO_N; i++)
        if (!memo[i].im || (memo[old].im && memo[i].tick < memo[old].tick))
            old = i;
    if (memo[old].im)
        eb_img_free(memo[old].im);
    memcpy(memo[old].key, key, (size_t)klen);
    memo[old].klen = klen;
    memo[old].im = c;
    memo[old].tick = ++memo_clock;
}

eb_img *eb_gfx_frame(int w, int h, double r, double bt, const uint8_t line[3], const uint8_t top[3], const uint8_t body[3], int header_h)
{
    unsigned char k[48];
    eb_img *im;
    float rf = (float)r, bf = (float)bt;
    memset(k, 0, sizeof k);
    k[0] = 'F';
    memcpy(k + 1, &w, 4); memcpy(k + 5, &h, 4); memcpy(k + 9, &rf, 4); memcpy(k + 13, &bf, 4); memcpy(k + 17, &header_h, 4);
    memcpy(k + 21, line, 3); memcpy(k + 24, top, 3); memcpy(k + 27, body, 3);
    if ((im = memo_get(k, 30)) != NULL)
        return im;
    im = frame_raw(w, h, r, bt, line, top, body, header_h);
    memo_put(k, 30, im);
    return im;
}

eb_img *eb_gfx_lcd(const char *text, int h, const uint8_t lit[3], const uint8_t ghost[3])
{
    unsigned char k[48];
    eb_img *im;
    size_t n = text ? strlen(text) : 0;
    if (n > 20)
        return lcd_raw(text, h, lit, ghost);               /* never the case in the program; not worth remembering */
    memset(k, 0, sizeof k);
    k[0] = 'L';
    memcpy(k + 1, &h, 4); memcpy(k + 5, lit, 3); memcpy(k + 8, ghost, 3);
    if (text)
        memcpy(k + 11, text, n);
    if ((im = memo_get(k, 32)) != NULL)
        return im;
    im = lcd_raw(text, h, lit, ghost);
    memo_put(k, 32, im);
    return im;
}
