/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "bear.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct { double x, y; } pt;

static double ease(double u)
{
    u = u < 0 ? 0 : (u > 1 ? 1 : u);
    return u * u * (3 - 2 * u);
}

/* convex polygon with corners rounded to radius r: out gets up to n * (steps + 1) points */
static int rounded_poly(const pt *p, int n, double r, int steps, pt *out)
{
    int i, k, m = 0;
    for (i = 0; i < n; i++) {
        pt p0 = p[(i + n - 1) % n], p1 = p[i], p2 = p[(i + 1) % n];
        double ax = p0.x - p1.x, ay = p0.y - p1.y, bx = p2.x - p1.x, by = p2.y - p1.y, la = hypot(ax, ay), lb = hypot(bx, by);
        double ang, t, h, bisx, bisy, lb2, cx, cy, s0, s1, da;
        ax /= la; ay /= la; bx /= lb; by /= lb;
        ang = acos(fmax(-1.0, fmin(1.0, ax * bx + ay * by)));
        t = r / tan(ang / 2);
        h = r / sin(ang / 2);
        bisx = ax + bx; bisy = ay + by;
        lb2 = hypot(bisx, bisy);
        cx = p1.x + bisx / lb2 * h;
        cy = p1.y + bisy / lb2 * h;
        s0 = atan2(p1.y + ay * t - cy, p1.x + ax * t - cx);
        s1 = atan2(p1.y + by * t - cy, p1.x + bx * t - cx);
        da = fmod(s1 - s0 + M_PI, 2 * M_PI);
        if (da < 0) da += 2 * M_PI;
        da -= M_PI;
        for (k = 0; k <= steps; k++) {
            out[m].x = cx + r * cos(s0 + da * k / steps);
            out[m].y = cy + r * sin(s0 + da * k / steps);
            m++;
        }
    }
    return m;
}

static int in_poly(const pt *p, int n, double x, double y)
{
    int i, j, in = 0;
    for (i = 0, j = n - 1; i < n; j = i++)
        if (((p[i].y > y) != (p[j].y > y)) && (x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x))
            in = !in;
    return in;
}

static int in_ellipse(double x, double y, double x0, double y0, double x1, double y1)
{
    double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, a = (x1 - x0) / 2, b = (y1 - y0) / 2;
    if (a <= 0 || b <= 0)
        return 0;
    return ((x - cx) / a) * ((x - cx) / a) + ((y - cy) / b) * ((y - cy) / b) <= 1.0;
}

/* thick arc of a circle bbox, width inward, angles in degrees clockwise from 3 o'clock (y down), like ImageDraw.arc */
static int in_arc(double x, double y, double x0, double y0, double x1, double y1, double a0, double a1, double width)
{
    double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, R = (x1 - x0) / 2, d = hypot(x - cx, y - cy), ang;
    if (d > R || d < R - width)
        return 0;
    ang = atan2(y - cy, x - cx) * 180.0 / M_PI;
    if (ang < 0) ang += 360.0;
    return ang >= a0 && ang <= a1;
}

int eb_bear_frame(unsigned char *rgba, int size, double t)
{
    const int SS = 4;
    int W = SS * size, x, y, k, i, side;
    double K = (double)W / 1024.0;
    double eyes = ease(t / 0.35) * (1 - ease((t - 2.2) / 0.4)), wink, up;
    unsigned char *shape, *mask, *tmp;      /* shape: 0 none, else 1..6 colour index */
    pt cups[2][64];
    int ncup[2];
    static const unsigned char COL[][3] = {{0, 0, 0}, {21, 23, 28}, {40, 44, 56}, {82, 90, 109}, {246, 240, 230}, {255, 255, 255}};
    double wc, wh, wl, wm;
    int iters;
    if (size < 16 || size > 256 || !rgba)
        return 1;
    wink = 1 - sin(M_PI * fmin(1.0, fmax(0.0, (t - 1.1) / 0.5)));     /* the wink lasts 0.5 s (Python 0.3 s): more frames of it */
    up = ease((t - 0.15) / 0.6) * (1 - ease((t - 1.9) / 0.55));
    wc = (int)(58 * K) / K; wh = fmax(1, (int)(10 * K)) / K; wl = (int)(12 * K) / K; wm = (int)(12 * K) / K;
    for (side = 0; side < 2; side++) {
        static const pt base[4] = {{88, 444}, {250, 404}, {250, 752}, {88, 712}};
        double cx0 = 169, cy0 = 578, cx1 = 232, cy1 = 270, ang = -(44.0 * M_PI / 180.0) * up, cx = cx0 + (cx1 - cx0) * up, cy = cy0 + (cy1 - cy0) * up;
        pt pts[4];
        for (i = 0; i < 4; i++) {
            double px = base[i].x - cx0, py = base[i].y - cy0, rx = px * cos(ang) + py * sin(ang), ry = -px * sin(ang) + py * cos(ang);
            pts[i].x = cx + rx; pts[i].y = cy + ry;
        }
        if (side) {                         /* mirrored, order reversed */
            pt m[4];
            for (i = 0; i < 4; i++) { m[i].x = 1024 - pts[3 - i].x; m[i].y = pts[3 - i].y; }
            memcpy(pts, m, sizeof pts);
        }
        ncup[side] = rounded_poly(pts, 4, 50, 10, cups[side]);
    }
    shape = (unsigned char *)calloc((size_t)W * W, 1);
    mask = (unsigned char *)calloc((size_t)W * W, 1);
    tmp = (unsigned char *)calloc((size_t)W * W, 1);
    if (!shape || !mask || !tmp) {
        free(shape); free(mask); free(tmp);
        return 1;
    }
    for (y = 0; y < W; y++)
        for (x = 0; x < W; x++) {
            double gx = (x + 0.5) / K, gy = (y + 0.5) / K;
            unsigned char c = 0;
            if (in_ellipse(gx, gy, 144, 184, 360, 400) || in_ellipse(gx, gy, 664, 184, 880, 400)) c = 1;
            if (in_ellipse(gx, gy, 184, 244, 840, 892)) c = 1;
            if (in_arc(gx, gy, 170, 230, 854, 914, 212, 328, wc)) c = 2;
            if (in_arc(gx, gy, 170, 230, 854, 914, 214, 326, wh)) c = 3;
            if (in_poly(cups[0], ncup[0], gx, gy) || in_poly(cups[1], ncup[1], gx, gy)) c = 2;
            if (in_ellipse(gx, gy, 372, 584, 652, 796)) c = 4;
            if (in_ellipse(gx, gy, 460, 602, 564, 670)) c = 1;
            if (fabs(gx - 512) <= wl / 2 && gy >= 668 && gy <= 708) c = 1;
            if (in_arc(gx, gy, 468, 686, 512, 730, 20, 160, wm) || in_arc(gx, gy, 512, 686, 556, 730, 20, 160, wm)) c = 1;
            if (eyes > 0.02) {
                double ryl = fmax(4, 30 * eyes), ryr = fmax(4, 30 * eyes * wink);
                if (in_ellipse(gx, gy, 396 - 30, 566 - ryl, 396 + 30, 566 + ryl) || in_ellipse(gx, gy, 628 - 30, 566 - ryr, 628 + 30, 566 + ryr)) c = 5;
            }
            shape[(size_t)y * W + x] = c;
            mask[(size_t)y * W + x] = c != 0;
        }
    iters = (int)floor(24 * K + 0.5);
    for (k = 0; k < iters; k++) {           /* one white outline around the whole figure */
        memcpy(tmp, mask, (size_t)W * W);
        for (y = 0; y < W; y++)
            for (x = 0; x < W; x++) {
                size_t o = (size_t)y * W + x;
                if (mask[o]) {
                    if (y > 0) tmp[o - W] = 1;
                    if (y < W - 1) tmp[o + W] = 1;
                    if (x > 0) tmp[o - 1] = 1;
                    if (x < W - 1) tmp[o + 1] = 1;
                    if (k % 2) {
                        if (y > 0 && x > 0) tmp[o - W - 1] = 1;
                        if (y < W - 1 && x < W - 1) tmp[o + W + 1] = 1;
                        if (y > 0 && x < W - 1) tmp[o - W + 1] = 1;
                        if (y < W - 1 && x > 0) tmp[o + W - 1] = 1;
                    }
                }
            }
        memcpy(mask, tmp, (size_t)W * W);
    }
    for (y = 0; y < size; y++)
        for (x = 0; x < size; x++) {
            double r = 0, g = 0, b = 0, a = 0;
            int ux, uy;
            for (uy = 0; uy < SS; uy++)
                for (ux = 0; ux < SS; ux++) {
                    int px = x * SS + ux, py = y * SS + uy;
                    size_t o = (size_t)py * W + px;
                    double cx = (px + 0.5) - W / 2.0, cy = (py + 0.5) - W / 2.0;
                    int circle = cx * cx + cy * cy <= (W / 2.0) * (W / 2.0);
                    if (shape[o]) {
                        r += COL[shape[o]][0]; g += COL[shape[o]][1]; b += COL[shape[o]][2]; a += 1;
                    } else if (mask[o]) {
                        r += 255; g += 255; b += 255; a += 1;
                    } else if (circle) {
                        r += 255; g += 117; b += 24; a += 1;
                    }
                }
            {
                unsigned char *o = rgba + ((size_t)y * size + x) * 4;
                if (a > 0) {
                    o[0] = (unsigned char)(r / a + 0.5); o[1] = (unsigned char)(g / a + 0.5); o[2] = (unsigned char)(b / a + 0.5);
                } else {
                    o[0] = o[1] = o[2] = 0;
                }
                o[3] = (unsigned char)(a * 255.0 / (SS * SS) + 0.5);
            }
        }
    free(shape); free(mask); free(tmp);
    return 0;
}
