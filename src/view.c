/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "viewkit.h"

static const int BAND_HZ[EB_BANDS] = {32, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
#define MIN_DB (-60.0)
#define WARN 0.75

static eb_rgb mixc(const ctx *c, eb_rgb a, eb_rgb b, double t) { (void)c; return eb_mix(a, b, t); }

eb_vk_rec eb_vk;                    /* where the hits of the drawing in progress are recorded */

eb_hit *vk_hit(int x0, int y0, int x1, int y1, int kind, int a, int b, const char *tip)
{
    eb_hit *h;
    if (!eb_vk.hits || eb_vk.n >= eb_vk.max)
        return NULL;
    h = &eb_vk.hits[eb_vk.n++];
    h->x0 = x0; h->y0 = y0; h->x1 = x1; h->y1 = y1;
    h->kind = kind; h->a = a; h->b = b;
    h->tip = tip;
    h->tipbuf[0] = 0;
    return h;
}
#define hit vk_hit



/* ---- shapes ---- */
void vk_pill(const ctx *c, double L, double T, eb_rgb col, int horizontal, double x, double y)
{
    int l = rnd(L), t = rnd(T);
    eb_img *im, *tr;
    int i, j;
    if (dry(c))
        return;
    im = eb_gfx_pill(l > t ? l : t, t, col.r, col.g, col.b);
    if (!im)
        return;
    if (horizontal) {           /* transpose: the pill is drawn lying down */
        tr = (eb_img *)calloc(1, sizeof *tr);
        if (tr) {
            tr->w = im->h; tr->h = im->w;
            tr->px = (uint8_t *)malloc((size_t)tr->w * tr->h * 4);
            if (tr->px) {
                for (j = 0; j < im->h; j++)
                    for (i = 0; i < im->w; i++)
                        memcpy(tr->px + ((size_t)i * tr->w + j) * 4, im->px + ((size_t)j * im->w + i) * 4, 4);
                eb_img_free(im);
                im = tr;
            } else {
                free(tr);
            }
        }
    }
    eb_cv_image_center_free(c->cv, im, x, y);
}

void vk_button(const ctx *c, double x, double y, const char *kind, int active, double r, int primary)
{
    const eb_theme *th = c->th;
    int size = rnd(2 * r), lit = active || primary;
    eb_layer lay[2];
    eb_rgb ring = primary ? eb_lighter(th->acc, 0.3) : th->btn_ring, fill = lit ? th->acc : th->btn, icol = lit ? th->icon_on : th->icon;
    if (dry(c))
        return;
    lay[0].rad = size / 2.0; lay[0].r = ring.r; lay[0].g = ring.g; lay[0].b = ring.b;
    lay[1].rad = size / 2.0 - 1; lay[1].r = fill.r; lay[1].g = fill.g; lay[1].b = fill.b;
    eb_cv_image_center_free(c->cv, eb_gfx_squircles(size, lay, 2), x, y);
    if (!strcmp(kind, "help"))
        eb_cv_text(c->cv, x, y - 1, "?", EB_FONT_BTN, icol, EB_ANCHOR_C);
    else
        eb_cv_image_center_free(c->cv, eb_gfx_icon(kind, (int)(size * 0.62), icol.r, icol.g, icol.b), x, y);
}

void vk_button_hit(double x, double y, double r, int id, const char *tip)
{
    hit((int)(x - r), (int)(y - r), (int)(x + r), (int)(y + r), EB_HIT_BTN, id, 0, tip);
}

/* ---- chips ---- */

static eb_rgb rainbow_cols[EB_BANDS];
eb_rgb *vk_rainbow(void) { return rainbow_cols; }

/* Press ripples: ring around the control, growing 1.5 px per step and fading, as in draw_fx of earbear.py. dx, dy shift the rects. */
void vk_ripples(const ctx *c, const eb_fx *fx, int n, int dx, int dy)
{
    int i;
    uint8_t col[3];
    if (dry(c) || !fx)
        return;
    col[0] = c->th->acc.r; col[1] = c->th->acc.g; col[2] = c->th->acc.b;
    for (i = 0; i < n; i++) {
        int w = fx[i].x1 - fx[i].x0, h = fx[i].y1 - fx[i].y0, step = fx[i].step, grow = (int)(1.5 * (step + 1));
        double r = fmin(h / 2.0, w > h * 1.6 ? 10.0 : h / 2.0), alpha = 0.38 * pow(1.0 - step / 6.0, 1.5);
        if (w <= 0 || h <= 0 || step < 0 || step > 5)
            continue;
        eb_cv_image_center_free(c->cv, eb_gfx_ripple(w, h, grow, 1.2, col, alpha, r), (fx[i].x0 + fx[i].x1) / 2.0 + dx, (fx[i].y0 + fx[i].y1) / 2.0 + dy);
    }
}

/* size: 0 normal (28 px), 1 compact, 2 large (the preset chips: a little bigger than Python's, Andrea 2026-12-04) */
int vk_chips(const ctx *c, double x, double y, double w, const chip *items, int n, int size)
{
    const int compact = size == 1, h = size == 2 ? 32 : 28, gap = compact ? 4 : 8, pad = compact ? 14 : (size == 2 ? 32 : 26);
    double cx = x, cy = y;
    eb_chip_pal pal;
    uint8_t rb[EB_BANDS][3];
    int i;
    const eb_theme *th = c->th;
    pal.chip[0] = th->chip.r; pal.chip[1] = th->chip.g; pal.chip[2] = th->chip.b;
    pal.line[0] = th->line.r; pal.line[1] = th->line.g; pal.line[2] = th->line.b;
    pal.acc[0] = th->acc.r; pal.acc[1] = th->acc.g; pal.acc[2] = th->acc.b;
    for (i = 0; i < EB_BANDS; i++) {
        rb[i][0] = rainbow_cols[i].r; rb[i][1] = rainbow_cols[i].g; rb[i][2] = rainbow_cols[i].b;
    }
    for (i = 0; i < n; i++) {
        const chip *it = &items[i];
        int extra, cw;
        if (it->state == 2) {
            if (!dry(c))
                eb_cv_text(c->cv, cx, cy + h / 2.0, it->text, EB_FONT_SMALL, th->dim, EB_ANCHOR_W);
            cx += eb_cv_measure(c->meas, EB_FONT_SMALL, it->text) + 12;
            continue;
        }
        extra = it->trash ? 20 : 0;
        cw = (int)(eb_cv_measure(c->meas, EB_FONT_ITEM, it->text) + pad + extra);
        if (cx > x && cx + cw > x + w) {
            cx = x;
            cy += h + 8;
        }
        if (!dry(c)) {
            uint8_t col3[3];
            col3[0] = it->color.r; col3[1] = it->color.g; col3[2] = it->color.b;
            eb_cv_image_nw_free(c->cv, eb_gfx_chip(cw, h, h / 2.0 < 12 ? h / 2.0 : 12, 1.4, it->state == 1,
                                                   it->has_color ? col3 : NULL, it->rainbow ? (const uint8_t (*)[3])rb : NULL, &pal), cx, cy);
            eb_cv_text(c->cv, cx + pad / 2.0, cy + h / 2.0, it->text, EB_FONT_ITEM, it->state == 1 ? th->fg : th->txt, EB_ANCHOR_W);
            if (it->trash)
                eb_cv_image_center_free(c->cv, eb_gfx_trash(13, th->dim.r, th->dim.g, th->dim.b), cx + cw - 16, cy + h / 2.0);
            if (it->hk)
                hit((int)cx, (int)cy, (int)cx + cw, (int)cy + h, it->hk - 1, it->ha, it->hb, it->tip);
        }
        cx += cw + gap;
    }
    return (int)(cy + h + 8);
}

void vk_frame_bt(const ctx *c, double cx, double cy, int w, int h, double r, double bt, eb_rgb line, eb_rgb top, eb_rgb body, int header)
{
    uint8_t l[3] = {line.r, line.g, line.b}, t[3] = {top.r, top.g, top.b}, b[3] = {body.r, body.g, body.b};
    if (dry(c))
        return;
    eb_cv_image_center_free(c->cv, eb_gfx_frame(w, h, r, bt, l, t, b, header), cx, cy);
}

void vk_frame(const ctx *c, double cx, double cy, int w, int h, double r, eb_rgb line, eb_rgb top, eb_rgb body, int header)
{
    vk_frame_bt(c, cx, cy, w, h, r, 1.0, line, top, body, header);
}

/* ---- sleep timer clock (wide layout) ---- */
static void fmt_clock(int secs, char *out)
{
    if (secs < 0)
        secs = 0;
    snprintf(out, 16, "%02d:%02d:%02d", secs / 3600, secs % 3600 / 60, secs % 60);
}

static int clock_widget(const ctx *c, double x, double y, double w, int secs, int running, const eb_view_state *st, double msg_y)
{
    const eb_theme *th = c->th;
    const int h = 34;
    eb_rgb lit = running ? mixc(c, th->bg, th->acc, 0.62) : mixc(c, th->bg, th->txt, 0.78), ghost = mixc(c, th->bg, th->txt, 0.09);
    uint8_t li[3] = {lit.r, lit.g, lit.b}, gh[3] = {ghost.r, ghost.g, ghost.b};
    char text[16];
    eb_img *lcd;
    int lw, lh = h + 20, n = 0;
    chip items[5];
    static const char *names[5] = {"+5m", "+30m", "+1h", "+2h", "Reset"};
    double cx, cw, cy;
    int y2, i;
    fmt_clock(secs, text);
    lcd = eb_gfx_lcd(text, h, li, gh);
    if (!lcd)
        return (int)y;
    lw = lcd->w + 30;
    if (!dry(c)) {
        vk_frame(c, x + lw / 2.0, y + lh / 2.0, lw, lh, 12, th->line, th->bg, th->bg, 0);
        eb_cv_image_center(c->cv, lcd, x + lw / 2.0, y + lh / 2.0);
        vk_button(c, x + lw + 26, y + lh / 2.0, running ? "stop" : "play", running, 16, 0);
        hit((int)x, (int)y, (int)x + lw, (int)y + lh, EB_HIT_CLOCK, 0, 0, "Click to type a time (e.g. 1:30, 90, 2h)");
        vk_button_hit(x + lw + 26, y + lh / 2.0, 16, 0, NULL);
        {
            eb_hit *hh = eb_vk.hits && eb_vk.n > 0 ? &eb_vk.hits[eb_vk.n - 1] : NULL;
            if (hh) {
                hh->kind = EB_HIT_SLEEP_PLAY;
                hh->tip = running ? "Stop the sleep timer" : "Start the sleep timer: playback stops when it ends";
            }
        }
    }
    eb_img_free(lcd);
    for (i = 0; i < 5; i++) {
        static const int mins[5] = {5, 30, 60, 120, 0};
        static const char *tips[5] = {"Add 5m (right-click: subtract)", "Add 30m (right-click: subtract)", "Add 1h (right-click: subtract)",
                                      "Add 2h (right-click: subtract)", "Back to 60 minutes"};
        memset(&items[n], 0, sizeof items[n]);
        items[n].text = names[i];
        items[n].hk = (i < 4 ? EB_HIT_SLEEP_ADD : EB_HIT_SLEEP_RESET) + 1;
        items[n].ha = mins[i];
        items[n].tip = tips[i];
        n++;
    }
    cx = x + lw + 64;
    cw = w - lw - 64;
    cy = y + (lh - 28) / 2.0;
    if (st->msg && !dry(c)) {
        char buf[256], *p, *nl;
        int line = 0, lines = 1, lht = eb_cv_measure(c->meas, EB_FONT_SMALL, "") , k;
        (void)lht;
        k = c->meas->text->line_height(c->meas->text->ctx, EB_FONT_SMALL);
        for (p = (char *)st->msg; *p; p++)
            if (*p == '\n')
                lines++;
        strncpy(buf, st->msg, sizeof buf - 1);
        buf[sizeof buf - 1] = 0;
        p = buf;
        while (p) {
            nl = strchr(p, '\n');
            if (nl)
                *nl = 0;
            eb_cv_text(c->cv, x + lw, msg_y - k * lines / 2.0 + k / 2.0 + line * k, p, EB_FONT_SMALL, st->msg_col, EB_ANCHOR_W);
            line++;
            p = nl ? nl + 1 : NULL;
        }
    }
    y2 = vk_chips(c, cx, cy, cw, items, n, 0);
    return y2 > (int)(y + lh + 8) ? y2 : (int)(y + lh + 8);
}

/* ---- volume row ---- */
static void toast_draw(const ctx *c, double cx, double y, const char *text, int level)
{
    const eb_theme *th = c->th;
    int w = eb_cv_measure(c->meas, EB_FONT_SMALL, text) + 36, h = 28, bw = 2;
    eb_rgb edge = level == 1 ? th->toast_warn : (level == 2 ? th->toast_err : th->toast_info);
    if (w > 560)
        w = 560;
    vk_pill(c, w, h, edge, 1, cx, y);
    vk_pill(c, w - 2 * bw, h - 2 * bw, th->panel_hi, 1, cx, y);
    if (!dry(c))
        eb_cv_text(c->cv, cx, y, text, EB_FONT_SMALL, th->fg, EB_ANCHOR_C);
}

static void volume_row(const ctx *c, double cx, double y, double half, double vol, int label, const eb_view_state *st, double squash)
{
    const eb_theme *th = c->th;
    double x0 = cx - half, x1 = cx + half, vx = x0 + vol * (x1 - x0), wx = x0 + WARN * (x1 - x0), t = 6, blue_to;
    int k;
    eb_layer lay[2];
    char buf[64];
    if (dry(c))
        return;
    vk_pill(c, x1 - x0 + t, t, th->track, 1, (x0 + x1) / 2, y);
    if (vol > WARN)
        vk_pill(c, vx - x0 + t, t, th->red, 1, (x0 + vx) / 2, y);
    blue_to = vx < wx ? vx : wx;
    if (blue_to > x0)
        vk_pill(c, blue_to - x0 + t, t, th->acc, 1, (x0 + blue_to) / 2, y);
    for (k = 0; k <= 10; k++) {
        double tx = x0 + k * 0.1 * (x1 - x0);
        eb_cv_vline(c->cv, (int)tx, (int)(y + 8), (int)(y + (k % 2 == 0 ? 16 : 12)), th->tick);
        if (k % 2 == 0 && vol <= WARN) {
            snprintf(buf, sizeof buf, "%d", rnd(k * 10.0));
            eb_cv_text(c->cv, tx, y + 25, buf, EB_FONT_TINY, th->tick, EB_ANCHOR_C);
        }
    }
    eb_cv_vline(c->cv, (int)wx, (int)(y - 7), (int)(y + 7), th->dim);
    lay[0].rad = 10; lay[0].r = th->knob_ring.r; lay[0].g = th->knob_ring.g; lay[0].b = th->knob_ring.b;
    lay[1].rad = 8.4; lay[1].r = th->knob.r; lay[1].g = th->knob.g; lay[1].b = th->knob.b;
    eb_cv_image_center_free(c->cv, squash > 0 ? eb_gfx_squash(20, lay, 2, 4.0, squash) : eb_gfx_squircles(20, lay, 2), vx, y);
    if (label)
        eb_cv_text(c->cv, x0 - 16, y, "VOLUME", EB_FONT_HEAD, th->dim, EB_ANCHOR_E);
    snprintf(buf, sizeof buf, "%d%%", rnd(vol * 100));
    eb_cv_text(c->cv, x1 + 18, y, buf, EB_FONT_ITEM, vol > WARN ? th->red : th->fg, EB_ANCHOR_W);
    if (vol > WARN)
        eb_cv_text(c->cv, (x0 + x1) / 2, y + 24, "High volume: protect your hearing", EB_FONT_SMALL, th->red, EB_ANCHOR_C);
    hit((int)(x0 - 12), (int)(y - 14), (int)(x1 + 12), (int)(y + 14), EB_HIT_VOL, 0, 0, "Volume (mouse wheel works too)");
    if (st->toast)
        toast_draw(c, cx, y + 54, st->toast, st->toast_level);
}

void eb_view_state_default(eb_view_state *st, const eb_theme *th)
{
    memset(st, 0, sizeof *st);
    st->th = th;
    st->vol = 0.35;
    st->timer_secs = -1;
    st->sleep_minutes = 60;
    memset(st->squash_u, 0, sizeof st->squash_u);
    st->msg_col = th->red;
    {
        int i;
        for (i = 0; i < EB_BANDS; i++)
            st->db[i] = -30.0;
    }
}

/* The compact view of earbear.py (draw_mini): play/pause at (36,46), the way back at (324,46), a short volume slider between them. */
static int mini_player(const ctx *c, const eb_view_state *st)
{
    vk_button(c, 36, 46, st->playing ? "pause" : "play", st->playing, 18, 0);
    vk_button_hit(36, 46, 18, EB_BTN_PLAY, st->playing ? "Pause" : "Play / Pause");
    vk_button(c, 324, 46, "mini", 0, 18, 0);
    vk_button_hit(324, 46, 18, EB_BTN_MINI, "Back to the full window");
    if (st->pomo_refs && !dry(c)) {           /* the Pomodoro timer: phase and time above the volume, a thin bar along the bottom */
        const eb_theme *th = c->th;
        double fill = eb_clamp(st->pomo_permille, 0, 1000) / 1000.0, L = EB_MINI_W - 24;
        eb_cv_text(c->cv, st->pomo_numbers ? 174 : 180, 14, st->pomo_phase, EB_FONT_SMALL, th->dim, st->pomo_numbers ? EB_ANCHOR_E : EB_ANCHOR_C);
        if (st->pomo_numbers)
            eb_cv_text(c->cv, 186, 14, st->pomo_clock, EB_FONT_ITEM, st->pomo_running ? th->acc : th->fg, EB_ANCHOR_W);
        vk_pill(c, L, 4, th->track, 1, EB_MINI_W / 2.0, EB_MINI_H - 5);
        if (fill > 0.0)
            vk_pill(c, fmax(4.0, L * fill), 4, th->acc, 1, 12 + fmax(4.0, L * fill) / 2.0, EB_MINI_H - 5);
        vk_hit(110, 2, 250, 26, EB_HIT_BTN, EB_BTN_TIMER_GO, 0, st->pomo_running ? "Pause the timer" : "Start the timer");
    }
    {
        eb_view_state s2 = *st;
        s2.toast = NULL;                                   /* no toast in the compact view */
        volume_row(c, 180, 46, 76, st->vol, 0, &s2, st->squash_u[EB_BANDS]);
    }
    return EB_MINI_H;
}

static int player(const ctx *c, const eb_view_state *st)
{
    const eb_theme *th = c->th;
    const int W = EB_VIEW_W;
    if (st->mini)
        return mini_player(c, st);
    int i, k;
    char buf[64];
    double top = 88, bot = 240;
    eb_rgb bandc[EB_BANDS];
    static const struct { int off; const char *kind; double r; int prim; } tr[8] = {
        {-236, "timer", 16, 0}, {-176, "mini", 16, 0}, {-116, "reset", 19, 0}, {-62, "down", 19, 0}, {0, "", 22.5, 1}, {62, "up", 19, 0},
        {116, "wave", 19, 0}, {176, "tune", 16, 0}};
    chip items[EB_PRESETS_N + 2 + EB_MAX_USER_PRESETS + 1];
    int n = 0, y, y2, hh = 40;
    eb_rgb card = eb_mix(th->bg, th->panel, 0.4);
    double top1 = 478, top2, ix = 40, bx0 = 24, bx1 = W - 24;
    int ytop_chips;

    eb_band_colors(bandc);
    for (i = 0; i < EB_BANDS; i++)
        rainbow_cols[i] = bandc[i];

    if (!dry(c)) {
        eb_cv_text(c->cv, 34, 30, "EARBEAR", EB_FONT_TITLE, th->fg, EB_ANCHOR_W);
        snprintf(buf, sizeof buf, "v%s", EB_VERSION);
        eb_cv_text(c->cv, 34 + eb_cv_measure(c->meas, EB_FONT_TITLE, "EARBEAR") + 10, 32, buf, EB_FONT_SMALL, th->dim, EB_ANCHOR_W);
        vk_button(c, W - 84, 30, "gear", st->sett, 15, 0);
        vk_button_hit(W - 84, 30, 15, EB_BTN_GEAR, "Program settings");
        vk_button(c, W - 40, 30, "help", st->about, 15, 0);
        vk_button_hit(W - 40, 30, 15, EB_BTN_HELP, "About EarBear");
        vk_frame(c, W / 2.0, (54 + 292) / 2.0, W - 48, 292 - 54, 16, th->line, th->panel_hi, th->panel, 0);
        for (k = 0; k <= 5; k++) {
            double ty = top + k * 0.2 * (bot - top);
            snprintf(buf, sizeof buf, "%d", rnd(100 - k * 0.2 * 100));
            eb_cv_text(c->cv, 108, ty, buf, EB_FONT_TINY, th->tick, EB_ANCHOR_E);
            eb_cv_text(c->cv, 128 + 67 * 9 + 20, ty, buf, EB_FONT_TINY, th->tick, EB_ANCHOR_W);
        }
        for (i = 0; i < EB_BANDS; i++) {
            int x = 128 + 67 * i;
            vk_pill(c, bot - top + 14, 5, th->track, 0, x, (top + bot) / 2);
            for (k = 0; k <= 5; k++) {
                int ty = (int)(top + k * 0.2 * (bot - top));
                eb_cv_hline(c->cv, x - 13, x - 8, ty, th->tick);
                eb_cv_hline(c->cv, x + 8, x + 13, ty, th->tick);
            }
            if (BAND_HZ[i] >= 1000)
                snprintf(buf, sizeof buf, "%dk", BAND_HZ[i] / 1000);
            else
                snprintf(buf, sizeof buf, "%d", BAND_HZ[i]);
            if (i == 0)
                strcat(buf, " Hz");
            eb_cv_text(c->cv, x, bot + 26, buf, EB_FONT_SMALL, th->dim, EB_ANCHOR_C);
            {
                eb_hit *bh = hit(x - 28, (int)top - 18, x + 28, (int)bot + 18, EB_HIT_BAND, i, 0, NULL);
                if (bh) {
                    snprintf(bh->tipbuf, sizeof bh->tipbuf, "%d Hz band", BAND_HZ[i]);
                    bh->tip = bh->tipbuf;
                }
            }
        }
        for (i = 0; i < EB_BANDS; i++) {
            eb_layer lay[2];
            eb_rgb lt = eb_lighter(bandc[i], 0.45);
            lay[0].rad = 11; lay[0].r = lt.r; lay[0].g = lt.g; lay[0].b = lt.b;
            lay[1].rad = 8; lay[1].r = bandc[i].r; lay[1].g = bandc[i].g; lay[1].b = bandc[i].b;
            eb_cv_image_center_free(c->cv, st->squash_u[i] > 0 ? eb_gfx_squash(22, lay, 2, 2.0, st->squash_u[i]) : eb_gfx_discs(22, lay, 2),
                                    128 + 67 * i, top + st->db[i] / MIN_DB * (bot - top));
        }
        for (i = 0; i < 8; i++) {
            if (i == 0 && !st->pomo_feature)
                continue;                                  /* the timer is switched off in Settings: no button, the toolbar is as before */
            int act = !strcmp(tr[i].kind, "wave") ? st->anim_on : (!strcmp(tr[i].kind, "tune") ? (st->ext && !(st->sett || st->about)) : (!strcmp(tr[i].kind, "timer") ? st->timer_open : 0));
            static const int ids[8] = {EB_BTN_TIMER, EB_BTN_MINI, EB_BTN_RESET, EB_BTN_DOWN, EB_BTN_PLAY, EB_BTN_UP, EB_BTN_WAVE, EB_BTN_TUNE};
            static const char *tips[8] = {"Pomodoro timer", "Compact view", "Reset all bands to equal", "Lower all bands", NULL, "Raise all bands",
                                          "Slowly move the bands", "Extended options"};
            vk_button(c, W / 2.0 + tr[i].off, 340, tr[i].prim ? (st->playing ? "pause" : "play") : tr[i].kind, act, tr[i].r, tr[i].prim);
            vk_button_hit(W / 2.0 + tr[i].off, 340, tr[i].r, ids[i], tips[i] ? tips[i] : (st->playing ? "Pause" : "Play (Space)"));
        }
    }
    volume_row(c, W / 2.0, 396, 210, st->vol, 1, st, st->squash_u[EB_BANDS]);

    /* preset chips */
    for (i = 0; i < EB_PRESETS_N; i++) {          /* EB_PRESET_NAMES ends with Sweep */
        memset(&items[n], 0, sizeof items[n]);
        items[n].text = EB_PRESET_NAMES[i];
        items[n].state = st->cur_preset && !strcmp(st->cur_preset, EB_PRESET_NAMES[i]);
        items[n].has_color = 1;
        items[n].color = eb_preset_color(th, EB_PRESET_NAMES[i]);
        items[n].hk = EB_HIT_PRESET + 1; items[n].ha = i; items[n].hb = 0;
        n++;
    }
    memset(&items[n], 0, sizeof items[n]);
    items[n].text = "Random";
    items[n].state = st->cur_preset && !strcmp(st->cur_preset, "Random");
    items[n].rainbow = 1;
    items[n].hk = EB_HIT_PRESET + 1; items[n].ha = 0; items[n].hb = 1;
    n++;
    for (i = 0; i < st->n_user; i++) {
        memset(&items[n], 0, sizeof items[n]);
        items[n].text = st->user[i];
        items[n].state = st->cur_preset && !strcmp(st->cur_preset, st->user[i]);
        items[n].has_color = 1;
        items[n].color = eb_name_color(st->user[i]);
        items[n].hk = EB_HIT_PRESET + 1; items[n].ha = i; items[n].hb = 2;
        items[n].tip = "Right-click to delete this preset";
        n++;
    }
    if (st->n_user < EB_MAX_USER_PRESETS) {
        memset(&items[n], 0, sizeof items[n]);
        items[n].text = "+";
        items[n].state = st->naming;
        items[n].hk = EB_HIT_PLUS + 1;
        items[n].tip = "Save the current sound as a preset";
        n++;
    }
    {
        ctx dc = *c;
        dc.cv = NULL;
        ytop_chips = (int)(top1 + hh + 12);
        y = vk_chips(&dc, ix, ytop_chips, W - 80, items, n, 2);
    }
    {
        int y_entry = y;
        if (st->naming)
            y += 38;
        y += 4;
        top2 = y + 30;
        {
            ctx dc = *c;
            int secs = st->timer_secs >= 0 ? st->timer_secs : st->sleep_minutes * 60;
            dc.cv = NULL;
            y2 = clock_widget(&dc, ix, top2 + hh + 12, W - 80, secs, st->timer_secs >= 0, st, top2 + hh / 2.0) + 2;
        }
        if (!dry(c)) {
            int secs = st->timer_secs >= 0 ? st->timer_secs : st->sleep_minutes * 60;
            vk_frame(c, (bx0 + bx1) / 2, (top1 + y) / 2, (int)(bx1 - bx0), (int)(y - top1), 18, th->line, th->panel_hi, card, hh);
            vk_frame(c, (bx0 + bx1) / 2, (top2 + y2) / 2, (int)(bx1 - bx0), (int)(y2 - top2), 18, th->line, th->panel_hi, card, hh);
            eb_cv_text(c->cv, bx0 + 18, top1 + hh / 2.0, "PRESETS", EB_FONT_HEAD, th->txt, EB_ANCHOR_W);
            vk_chips(c, ix, ytop_chips, W - 80, items, n, 2);
            if (st->naming) {
                eb_cv_rect(c->cv, (int)ix, y_entry, (int)ix + 239, y_entry + 27, th->chip, th->acc);
                if (!st->name_text || !st->name_text[0])
                    eb_cv_vline(c->cv, (int)ix + 4, y_entry + 5, y_entry + 22, th->fg);
            }
            if (st->naming && st->name_text && st->name_text[0]) {
                int tw2 = eb_cv_measure(c->meas, EB_FONT_ITEM, st->name_text);
                eb_cv_text(c->cv, ix + 5, y_entry + 14, st->name_text, EB_FONT_ITEM, th->fg, EB_ANCHOR_W);
                eb_cv_vline(c->cv, (int)ix + 5 + tw2, y_entry + 5, y_entry + 22, th->fg);
            }
            eb_cv_text(c->cv, bx0 + 18, top2 + hh / 2.0, "SLEEP TIMER", EB_FONT_HEAD, th->txt, EB_ANCHOR_W);
            clock_widget(c, ix, top2 + hh + 12, W - 80, secs, st->timer_secs >= 0, st, top2 + hh / 2.0);
            if (st->tip) {
                int tw = st->tip_w, tx = st->tip_x0, ty = st->tip_y0;
                eb_cv_rect(c->cv, tx, ty, tx + tw, ty + 24, th->tip_bg, th->line);
                eb_cv_text(c->cv, tx + 9, ty + 12, st->tip, EB_FONT_SMALL, th->tip_fg, EB_ANCHOR_W);
            }
        }
    }
    return y2 + 20;
}

int eb_view_height(const eb_text_ops *text, const eb_view_state *st)
{
    eb_canvas *meas;
    ctx c;
    int h;
    if (!st || !st->th)
        return 0;
    meas = eb_cv_new(1, 1, text);
    if (!meas)
        return 0;
    c.cv = NULL;
    c.meas = meas;
    c.th = st->th;
    h = player(&c, st);
    eb_cv_free(meas);
    return h;
}

/* A question box in the style of the program's cards, centred in the window, over a dimmed player. Only its two buttons can be hit. */
static void dialog(const ctx *c, const eb_view_state *st)
{
    const eb_theme *th = c->th;
    const int W = EB_VIEW_W, H = c->cv->h, bw = 440, bh = 170, hh = 40;
    int x0 = (W - bw) / 2, y0 = (H - bh) / 2;
    chip items[2];
    int w1, w2;
    double bx;
    eb_cv_shade(c->cv, th->bg, 170);
    eb_vk.n = 0;
    vk_frame(c, W / 2.0, H / 2.0, bw, bh, 18, th->line, th->panel_hi, eb_mix(th->bg, th->panel, 0.4), hh);
    eb_cv_text(c->cv, x0 + 18, y0 + hh / 2.0, st->dlg_title, EB_FONT_HEAD, th->txt, EB_ANCHOR_W);
    eb_cv_text(c->cv, x0 + 24, y0 + hh + 30, st->dlg_text, EB_FONT_ITEM, th->fg, EB_ANCHOR_W);
    memset(items, 0, sizeof items);
    items[0].text = "Cancel";
    items[0].hk = EB_HIT_DLG_NO + 1;
    items[1].text = st->dlg_yes ? st->dlg_yes : "OK";
    items[1].has_color = 1;
    items[1].color = th->red;
    items[1].hk = EB_HIT_DLG_YES + 1;
    w1 = eb_cv_measure(c->meas, EB_FONT_ITEM, items[0].text) + 32;
    w2 = eb_cv_measure(c->meas, EB_FONT_ITEM, items[1].text) + 32;
    bx = x0 + bw - 24 - (w1 + 8 + w2);
    vk_chips(c, bx, y0 + bh - 24 - 32, w1 + w2 + 20, items, 2, 2);
}

int eb_view_player(eb_canvas *cv, const eb_view_state *st)
{
    ctx c;
    if (!cv || !st || !st->th)
        return 0;
    c.cv = cv;
    c.meas = cv;
    c.th = st->th;
    eb_cv_fill(cv, st->th->bg);
    eb_vk.hits = st->hits; eb_vk.max = st->max_hits; eb_vk.n = 0;
    {
        int h = player(&c, st);
        if (st->dlg_title)
            dialog(&c, st);
        vk_ripples(&c, st->fx, st->n_fx, 0, 0);
        ((eb_view_state *)st)->n_hits = eb_vk.n;
        eb_vk.hits = NULL;
        return h;
    }
}
