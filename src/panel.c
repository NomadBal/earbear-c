/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "logo.h"
#include "panel.h"
#include "pomo.h"
#include "viewkit.h"

#define HH 42                       /* card header height */
#define SMALL_LS 15                 /* line height of the small font in the Python version (Tk linespace of 11 px) */

typedef struct { const char *label; double v; } optdef;

static const optdef FOCUS_W[] = {{"Narrow", 36}, {"Medium", 24}, {"Wide", 12}};
static const optdef SPREAD[] = {{"Mono", 0}, {"Narrow", 0.4}, {"Normal", 1}, {"Wide", 2.5}};
static const optdef PITCH[] = {{"Lower", 1}, {"Higher", 2}, {"Drift", 3}, {"Reset", 0}};
static const optdef ONOFF[] = {{"Off", 0}, {"On", 1}};
static const optdef CYCLE_EVERY[] = {{"1 min", 60}, {"2 min", 120}, {"5 min", 300}, {"10 min", 600}};
static const optdef ANIM_PAT[] = {{"Random", 0}, {"Wave", 1}};
static const optdef ANIM_DEPTH[] = {{"Light", 4}, {"Deep", 12}};
static const optdef ANIM_COUNT[] = {{"1", 1}, {"2", 2}, {"3", 3}, {"4", 4}};
static const optdef ANIM_SPEED[] = {{"\xC3\xB7" "8", 0.125}, {"\xC3\xB7" "4", 0.25}, {"\xC3\xB7" "2", 0.5}, {"1\xC3\x97", 1}, {"2\xC3\x97", 2}, {"4\xC3\x97", 4}, {"8\xC3\x97", 8}};
static const optdef ANIM_DIR[] = {{"Dips", 0}, {"Peaks", 1}};
static const optdef BIN_PRESET[] = {{"Delta 2 Hz", 2}, {"Theta 6 Hz", 6}, {"Alpha 10 Hz", 10}, {"Beta 18 Hz", 18}, {"Gamma 40 Hz", 40}};
static const optdef CHIMES[] = {{"Bell", 0}, {"Glass", 1}, {"Marimba", 2}, {"Bowl", 3}};
static const optdef RH_PAT[] = {{"Single", 0}, {"Double", 1}, {"Train", 2}, {"Heartbeat", 3}, {"Drops", 4}, {"Crackle", 5}, {"Storm", 6}};
static const optdef THEME[] = {{"Dark", 0}, {"Light", 1}, {"OLED", 2}, {"Auto", 3}};
static const optdef TOPMOST[] = {{"Off", 0}, {"On", 1}, {"Compact", 2}};
static const optdef AWAKE[] = {{"Off", 0}, {"System", 1}, {"Screen", 2}};
static const optdef HOTKEY[] = {{"Off", 0}, {"N", 1}, {"P", 2}, {"Space", 3}};
static const optdef EXPORT_MIN[] = {{"5 min", 5}, {"10 min", 10}, {"30 min", 30}};
static const optdef POMO_SOUND[] = {{"Ding", 1}, {"Plip", 2}, {"Off", 0}};
#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const struct { const optdef *d; int n; } OPTS[EB_OPT_ABOUT_TOOL + 1] = {
    [EB_OPT_FOCUS_W] = {FOCUS_W, N(FOCUS_W)}, [EB_OPT_SPREAD] = {SPREAD, N(SPREAD)}, [EB_OPT_PITCH] = {PITCH, N(PITCH)},
    [EB_OPT_CYCLE] = {ONOFF, 2}, [EB_OPT_CYCLE_EVERY] = {CYCLE_EVERY, N(CYCLE_EVERY)}, [EB_OPT_ANIM_ON] = {ONOFF, 2},
    [EB_OPT_ANIM_PAT] = {ANIM_PAT, 2}, [EB_OPT_ANIM_DEPTH] = {ANIM_DEPTH, 2}, [EB_OPT_ANIM_COUNT] = {ANIM_COUNT, 4},
    [EB_OPT_ANIM_SPEED] = {ANIM_SPEED, N(ANIM_SPEED)}, [EB_OPT_ANIM_DIR] = {ANIM_DIR, 2}, [EB_OPT_BIN_ON] = {ONOFF, 2},
    [EB_OPT_BIN_PRESET] = {BIN_PRESET, N(BIN_PRESET)}, [EB_OPT_CUE_SOUND] = {CHIMES, 4}, [EB_OPT_SW_ON] = {ONOFF, 2},
    [EB_OPT_RH_ON] = {ONOFF, 2}, [EB_OPT_RH_PAT] = {RH_PAT, 7}, [EB_OPT_THEME] = {THEME, 4}, [EB_OPT_AUTOSTART] = {ONOFF, 2},
    [EB_OPT_TRAY] = {ONOFF, 2}, [EB_OPT_TOPMOST] = {TOPMOST, 3}, [EB_OPT_FADE] = {ONOFF, 2}, [EB_OPT_MEDIA] = {ONOFF, 2},
    [EB_OPT_DUCK] = {ONOFF, 2}, [EB_OPT_AWAKE] = {AWAKE, 3}, [EB_OPT_WIND] = {ONOFF, 2}, [EB_OPT_HOTKEY] = {HOTKEY, 4},
    [EB_OPT_EXPORT_MIN] = {EXPORT_MIN, 3}, [EB_OPT_DEBUG] = {ONOFF, 2}, [EB_OPT_PAUSE_DEV] = {ONOFF, 2},
    [EB_OPT_POMO_ON] = {ONOFF, 2}, [EB_OPT_POMO_AUTO] = {ONOFF, 2}, [EB_OPT_POMO_NUMBERS] = {ONOFF, 2},
    [EB_OPT_POMO_SOUND] = {POMO_SOUND, 3}, [EB_OPT_POMO_REPEAT] = {ONOFF, 2},
};

/* Buttons that are actions (Export, the About tools) have no table: their value is the index. */
double eb_opt_value(int opt, int idx) { return OPTS[opt].d && idx >= 0 && idx < OPTS[opt].n ? OPTS[opt].d[idx].v : (double)idx; }
int eb_opt_count(int opt) { return OPTS[opt].n; }

/* ---- sliders: range, log or linear ---- */
static const struct { double lo, hi; int log; } SL[EB_SL_COUNT] = {
    [EB_SL_FOCUS_F] = {40, 12000, 1}, [EB_SL_BIN_CARRIER] = {100, 500, 0}, [EB_SL_BIN_BEAT] = {1, 40, 0}, [EB_SL_BIN_LEVEL] = {-36, -6, 0},
    [EB_SL_SW_DEPTH] = {0.05, 1, 0}, [EB_SL_SW_PERIOD] = {4, 20, 0}, [EB_SL_RH_RATE] = {20, 180, 0}, [EB_SL_RH_DENS] = {1, 200, 1},
    [EB_SL_RH_TONE] = {30, 6000, 1}, [EB_SL_RH_DECAY] = {5, 400, 1}, [EB_SL_RH_LEVEL] = {-30, 0, 0},
};

double eb_slider_value(int id, double t)
{
    t = eb_clamp(t, 0, 1);
    return SL[id].log ? SL[id].lo * pow(SL[id].hi / SL[id].lo, t) : SL[id].lo + t * (SL[id].hi - SL[id].lo);
}

double eb_slider_pos(int id, double v)
{
    double t;
    if (!(v > SL[id].lo))
        return 0.0;
    t = SL[id].log ? log(v / SL[id].lo) / log(SL[id].hi / SL[id].lo) : (v - SL[id].lo) / (SL[id].hi - SL[id].lo);
    return t < 0 ? 0 : (t > 1 ? 1 : t);
}

typedef struct { const ctx *c; const eb_panel_state *st; } pc;

static void text(const ctx *c, double x, double y, const char *s, int font, eb_rgb col, int anchor)
{
    if (!dry(c))
        eb_cv_text(c->cv, x, y, s, font, col, anchor);
}

/* ---- pieces ---- */
static double slider(const ctx *c, double bx, double y, const char *label, int id, double val, const char *valtext)
{
    const eb_theme *th = c->th;
    double x0 = bx + 84, x1 = x0 + 170, yy = y + 14, t = eb_slider_pos(id, val), vx = x0 + t * (x1 - x0);
    eb_layer lay[2];
    if (!dry(c)) {
        text(c, bx, yy, label, EB_FONT_SMALL, th->dim, EB_ANCHOR_W);
        vk_pill(c, x1 - x0 + 5, 5, th->track, 1, (x0 + x1) / 2, yy);
        if (vx > x0)
            vk_pill(c, vx - x0 + 5, 5, th->acc, 1, (x0 + vx) / 2, yy);
        lay[0].rad = 8; lay[0].r = th->knob_ring.r; lay[0].g = th->knob_ring.g; lay[0].b = th->knob_ring.b;
        lay[1].rad = 6.5; lay[1].r = th->knob.r; lay[1].g = th->knob.g; lay[1].b = th->knob.b;
        eb_cv_image_center_free(c->cv, eb_gfx_squircles(16, lay, 2), vx, yy);
        text(c, x1 + 14, yy, valtext, EB_FONT_SMALL, th->fg, EB_ANCHOR_W);
        vk_hit((int)(x0 - 10), (int)y, (int)(x1 + 10), (int)(y + 28), EB_PH_SLIDER, id, 0, NULL);
    }
    return y + 32;
}

/* a labelled row of option buttons */
static double row(const ctx *c, const eb_panel_state *st, double bx, double bw, double y, const char *label, int opt, int cur_idx, int compact)
{
    chip items[12];
    int i, n = 0, cnt = OPTS[opt].n;
    (void)st;
    if (label) {
        memset(&items[n], 0, sizeof items[n]);
        items[n].text = label;
        items[n].state = 2;
        n++;
    }
    for (i = 0; i < cnt; i++) {
        memset(&items[n], 0, sizeof items[n]);
        items[n].text = OPTS[opt].d[i].label;
        items[n].state = i == cur_idx;
        items[n].hk = EB_PH_OPT + 1; items[n].ha = opt; items[n].hb = i;
        n++;
    }
    return vk_chips(c, bx, y, bw, items, n, compact ? 1 : 0);
}

static int idx_of(int opt, double v)
{
    int i, best = -1;
    double bd = 1e18;
    for (i = 0; i < OPTS[opt].n; i++)
        if (fabs(OPTS[opt].d[i].v - v) < bd) { bd = fabs(OPTS[opt].d[i].v - v); best = i; }
    return bd < 1e-6 ? best : -1;
}

static double sub(const ctx *c, double bx, double bw, double y, const char *title)
{
    char up[48];
    size_t i;
    for (i = 0; title[i] && i < sizeof up - 1; i++)
        up[i] = (char)((title[i] >= 'a' && title[i] <= 'z') ? title[i] - 32 : title[i]);
    up[i] = 0;
    if (!dry(c)) {
        eb_cv_text(c->cv, bx, y + 9, up, EB_FONT_SMALL, c->th->dim, EB_ANCHOR_W);
        eb_cv_hline(c->cv, (int)(bx + eb_cv_measure(c->meas, EB_FONT_SMALL, up) + 10), (int)(bx + bw), (int)(y + 10), c->th->line);
    }
    return y + 30;
}

static void badge(const ctx *c, double cx, double cy, int is_open)
{
    const eb_theme *th = c->th;
    eb_rgb ring, fill, icol;
    eb_layer lay[2];
    const int d = 24;
    if (dry(c))
        return;
    if (is_open) {
        ring = fill = th->acc;
        icol = th->icon_on;
    } else {
        ring = eb_mix(th->acc, th->panel, 0.45);
        fill = eb_mix(th->acc, th->panel, 0.82);
        icol = th->acc;
    }
    lay[0].rad = d / 2.0; lay[0].r = ring.r; lay[0].g = ring.g; lay[0].b = ring.b;
    lay[1].rad = d / 2.0 - 1; lay[1].r = fill.r; lay[1].g = fill.g; lay[1].b = fill.b;
    eb_cv_image_center_free(c->cv, eb_gfx_squircles(d, lay, 2), cx, cy);
    eb_cv_image_center_free(c->cv, eb_gfx_icon(is_open ? "chev_d" : "chev_r", 16, icol.r, icol.g, icol.b), cx, cy);
}

/* ---- sections ---- */
typedef double (*secfn)(const ctx *, const eb_panel_state *, double bx, double bw, double y);

static const char *fmt_hz(double v, char *b, size_t n) { if (v < 1000) snprintf(b, n, "%.0f Hz", v); else snprintf(b, n, "%.1f kHz", v / 1000); return b; }

static double s_focus(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    char b[32];
    y = slider(c, bx, y, "frequency", EB_SL_FOCUS_F, st->focus_f, fmt_hz(st->focus_f, b, sizeof b));
    return row(c, st, bx, bw, y, "width", EB_OPT_FOCUS_W, idx_of(EB_OPT_FOCUS_W, st->focus_slope), 0);
}
static double s_stereo(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    return row(c, st, bx, bw, y, "spread", EB_OPT_SPREAD, idx_of(EB_OPT_SPREAD, st->spread), 0);
}
static double s_pitch(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    int cur = st->tape_mode ? st->tape_mode - 1 : -1;       /* Lower, Higher, Drift are indexes 0..2 */
    return row(c, st, bx, bw, y, NULL, EB_OPT_PITCH, cur, 0);
}
static double s_rotation(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    y = row(c, st, bx, bw, y, "rotate presets", EB_OPT_CYCLE, st->cycle ? 1 : 0, 0);
    return row(c, st, bx, bw, y, "every", EB_OPT_CYCLE_EVERY, idx_of(EB_OPT_CYCLE_EVERY, st->cycle_every), 0);
}
static double s_motion(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_anim *a = &st->anim;
    chip items[3];
    y = row(c, st, bx, bw, y, "state", EB_OPT_ANIM_ON, a->on ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "pattern", EB_OPT_ANIM_PAT, a->wave ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "depth", EB_OPT_ANIM_DEPTH, idx_of(EB_OPT_ANIM_DEPTH, a->depth), 0);
    y = row(c, st, bx, bw, y, "bands", EB_OPT_ANIM_COUNT, idx_of(EB_OPT_ANIM_COUNT, a->count), 0);
    y = row(c, st, bx, bw, y, "speed", EB_OPT_ANIM_SPEED, idx_of(EB_OPT_ANIM_SPEED, a->speed), 1);
    memset(items, 0, sizeof items);
    items[0].text = "direction"; items[0].state = 2;
    items[1].text = "Dips"; items[1].state = a->down; items[1].hk = EB_PH_OPT + 1; items[1].ha = EB_OPT_ANIM_DIR; items[1].hb = 0;
    items[2].text = "Peaks"; items[2].state = a->up; items[2].hk = EB_PH_OPT + 1; items[2].ha = EB_OPT_ANIM_DIR; items[2].hb = 1;
    return vk_chips(c, bx, y, bw, items, 3, 0);
}
static double s_binaural(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_binaural *b = &st->bin;
    char t[32];
    y = row(c, st, bx, bw, y, "state", EB_OPT_BIN_ON, b->on ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "presets", EB_OPT_BIN_PRESET, idx_of(EB_OPT_BIN_PRESET, b->beat), 0);
    snprintf(t, sizeof t, "%.0f Hz", b->carrier);
    y = slider(c, bx, y, "carrier", EB_SL_BIN_CARRIER, b->carrier, t);
    snprintf(t, sizeof t, "%.1f Hz", b->beat);
    y = slider(c, bx, y, "beat", EB_SL_BIN_BEAT, b->beat, t);
    snprintf(t, sizeof t, "%.0f dB", b->level);
    y = slider(c, bx, y, "level", EB_SL_BIN_LEVEL, b->level, t);
    text(c, bx, y + 4, "Needs headphones. Effects differ between people.", EB_FONT_SMALL, c->th->dim, EB_ANCHOR_W);
    return y + 24;
}

static void fmt_clock(int secs, char *out)
{
    if (secs < 0) secs = 0;
    snprintf(out, 16, "%02d:%02d:%02d", secs / 3600, secs % 3600 / 60, secs % 60);
}

static double s_cues(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_theme *th = c->th;
    const int h = 34, running = st->cue_on, lh = h + 20;
    static const char *names[5] = {"+5m", "+30m", "+1h", "+2h", "Reset"};
    static const int mins[5] = {5, 30, 60, 120, 0};
    eb_rgb lit = running ? eb_mix(th->bg, th->acc, 0.62) : eb_mix(th->bg, th->txt, 0.78), ghost = eb_mix(th->bg, th->txt, 0.09);
    uint8_t li[3] = {lit.r, lit.g, lit.b}, gh[3] = {ghost.r, ghost.g, ghost.b};
    char t[16];
    chip items[5];
    eb_img *lcd;
    int lw, i;
    fmt_clock(st->cue_secs, t);
    lcd = eb_gfx_lcd(t, h, li, gh);
    if (!lcd)
        return y;
    lw = lcd->w + 30;
    if (!dry(c)) {
        vk_frame(c, bx + lw / 2.0, y + lh / 2.0, lw, lh, 12, th->line, th->bg, th->bg, 0);
        eb_cv_image_center(c->cv, lcd, bx + lw / 2.0, y + lh / 2.0);
        vk_button(c, bx + lw + 26, y + lh / 2.0, running ? "stop" : "play", running, 16, 0);
        vk_hit((int)bx, (int)y, (int)bx + lw, (int)y + lh, EB_PH_CLOCK, 0, 0, "Click to type a time (e.g. 30, 1:30, 2h)");
        vk_hit((int)(bx + lw + 10), (int)(y + lh / 2.0 - 16), (int)(bx + lw + 42), (int)(y + lh / 2.0 + 16), EB_PH_CUE_PLAY, 0, 0,
               running ? "Stop the time cues" : "Start the time cues (always off at launch)");
    }
    eb_img_free(lcd);
    memset(items, 0, sizeof items);
    for (i = 0; i < 5; i++) {
        items[i].text = names[i];
        items[i].hk = EB_PH_CUE_ADD + 1; items[i].ha = mins[i];
        items[i].tip = i == 4 ? "Back to 30 minutes" : "Add time (right-click: subtract)";
    }
    y = vk_chips(c, bx, y + lh + 8, bw, items, 5, 0);
    y = row(c, st, bx, bw, y, "sound", EB_OPT_CUE_SOUND, st->chime_kind, 0);
    if (running && !st->playing) {
        text(c, bx, y + 2, "Counting resumes when playing", EB_FONT_SMALL, th->dim, EB_ANCHOR_W);
        y += 22;
    }
    return y;
}

static double s_waves(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    char t[32];
    y = row(c, st, bx, bw, y, "state", EB_OPT_SW_ON, st->sw.on ? 1 : 0, 0);
    snprintf(t, sizeof t, "%d%%", rnd(st->sw.depth * 100));
    y = slider(c, bx, y, "depth", EB_SL_SW_DEPTH, st->sw.depth, t);
    snprintf(t, sizeof t, "%.1f s", st->sw.period);
    return slider(c, bx, y, "period", EB_SL_SW_PERIOD, st->sw.period, t);
}

static double s_rhythm(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_rhythm *r = &st->rh;
    char t[32];
    y = row(c, st, bx, bw, y, "state", EB_OPT_RH_ON, r->on ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, NULL, EB_OPT_RH_PAT, r->pattern, 0);
    if (r->pattern == EB_RH_DROPS || r->pattern == EB_RH_CRACKLE || r->pattern == EB_RH_STORM) {
        snprintf(t, sizeof t, "%.0f /s", r->drops);
        y = slider(c, bx, y, "density", EB_SL_RH_DENS, r->drops, t);
    } else {
        snprintf(t, sizeof t, "%.0f /min", r->bpm);
        y = slider(c, bx, y, "rate", EB_SL_RH_RATE, r->bpm, t);
    }
    snprintf(t, sizeof t, "%.0f Hz", r->tone);
    y = slider(c, bx, y, "tone", EB_SL_RH_TONE, r->tone, t);
    snprintf(t, sizeof t, "%.0f ms", r->decay);
    y = slider(c, bx, y, "decay", EB_SL_RH_DECAY, r->decay, t);
    snprintf(t, sizeof t, "%.0f dB", r->level);
    return slider(c, bx, y, "level", EB_SL_RH_LEVEL, r->level, t);
}

static double s_appearance(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    return row(c, st, bx, bw, y, "theme", EB_OPT_THEME, st->theme_light, 0);
}
static double s_window(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    y = row(c, st, bx, bw, y, "start with Windows", EB_OPT_AUTOSTART, st->autostart ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "close to tray", EB_OPT_TRAY, st->tray ? 1 : 0, 0);
    return row(c, st, bx, bw, y, "always on top", EB_OPT_TOPMOST, st->topmost, 0);
}
static double s_audio(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    y = row(c, st, bx, bw, y, "fade in/out", EB_OPT_FADE, st->fade ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "media keys", EB_OPT_MEDIA, st->media ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "volume down for videos and music", EB_OPT_DUCK, st->duck ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "pause when the output changes", EB_OPT_PAUSE_DEV, st->pause_dev ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "keep awake", EB_OPT_AWAKE, st->awake, 0);
    y = row(c, st, bx, bw, y, "sleep fade-out", EB_OPT_WIND, st->wind ? 1 : 0, 0);
    return row(c, st, bx, bw, y, "play/pause Ctrl+Alt+", EB_OPT_HOTKEY, st->hotkey, 0);
}
static double s_export(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    chip it;
    y = row(c, st, bx, bw, y, "length", EB_OPT_EXPORT_MIN, idx_of(EB_OPT_EXPORT_MIN, st->export_min), 0);
    memset(&it, 0, sizeof it);
    it.text = "Export the current sound...";
    it.hk = EB_PH_OPT + 1; it.ha = EB_OPT_EXPORT_GO;
    return vk_chips(c, bx, y, bw, &it, 1, 0);
}

/* About */
static double a_head(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_theme *th = c->th;
    double cx = bx + bw / 2;
    char t[64];
    static const char *ln[3] = {"Designed by NomadBal. Code written with the help", "of AI (Claude by Anthropic), then reviewed", "and tested by the author."};
    int i;
    if (!dry(c)) {
        eb_img logo;
        int x0 = (int)floor(cx + 0.5) - EB_LOGO_SIZE / 2, y0 = (int)floor(y + 46 + 0.5) - EB_LOGO_SIZE / 2;
        logo.w = EB_LOGO_SIZE; logo.h = EB_LOGO_SIZE; logo.px = st->egg ? (uint8_t *)st->egg : (uint8_t *)EB_LOGO;
        eb_cv_image_nw(c->cv, &logo, x0, y0);
        vk_hit(x0, y0, x0 + EB_LOGO_SIZE, y0 + EB_LOGO_SIZE, EB_PH_LOGO, 0, 0, NULL);
        eb_cv_text(c->cv, cx, y + 100, "EarBear", EB_FONT_BIG, th->fg, EB_ANCHOR_C);
        snprintf(t, sizeof t, "Version %s", st->version);
        eb_cv_text(c->cv, cx, y + 126, t, EB_FONT_ITEM, th->dim, EB_ANCHOR_C);
        eb_cv_text(c->cv, cx, y + 150, "Local ambient noise generator", EB_FONT_ITEM, th->txt, EB_ANCHOR_C);
        eb_cv_text(c->cv, cx, y + 174, "github.com/NomadBal", EB_FONT_ITEM, th->acc, EB_ANCHOR_C);
        for (i = 0; i < 3; i++)
            eb_cv_text(c->cv, cx, y + 204 + SMALL_LS / 2.0 + i * SMALL_LS, ln[i], EB_FONT_SMALL, th->dim, EB_ANCHOR_C);
    }
    return y + 254;
}
static double a_system(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    int i;
    (void)bw;
    for (i = 0; i < st->n_about; i++) {
        text(c, bx, y + SMALL_LS / 2.0, st->about_lines[i], EB_FONT_SMALL, c->th->dim, EB_ANCHOR_W);
        y += SMALL_LS + 5;
    }
    return y;
}
static double a_log(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_theme *th = c->th;
    const int h = 104;
    const char *p = st->log_text ? st->log_text : "";
    int line = 0, shown = 0;
    double yy = y + 1 + 6;
    if (!dry(c)) {
        eb_cv_rect(c->cv, (int)bx, (int)y, (int)(bx + bw - 1), (int)(y + h - 1), th->panel, th->line);
        while (*p && yy <= y + h - 8) {
            char buf[200];
            const char *e = strchr(p, '\n');
            size_t n = e ? (size_t)(e - p) : strlen(p);
            if (n > sizeof buf - 1) n = sizeof buf - 1;
            memcpy(buf, p, n);
            buf[n] = 0;
            if (n && buf[n - 1] == '\r') buf[n - 1] = 0;
            while (n > 0 && eb_cv_measure(c->meas, EB_FONT_MONO, buf) > bw - 24)       /* the box clips long lines */
                buf[--n] = 0;
            if (line >= st->log_scroll) {
                eb_cv_text(c->cv, bx + 1 + 10, yy + 7.5, buf, EB_FONT_MONO, th->txt, EB_ANCHOR_W);
                yy += 16;
                shown++;
            }
            line++;
            p = e ? e + 1 : p + strlen(p);
        }
        (void)shown;
        vk_hit((int)bx, (int)y, (int)(bx + bw), (int)(y + h), EB_PH_LOG, 0, 0, NULL);
    }
    return y + h + 4;
}
static double a_tools(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    static const char *names[4] = {"Open log", "Data folder", "Program folder", "Copy info"};
    chip items[4], d[3];
    int i;
    memset(items, 0, sizeof items);
    for (i = 0; i < 4; i++) {
        items[i].text = names[i];
        items[i].hk = EB_PH_OPT + 1; items[i].ha = EB_OPT_ABOUT_TOOL; items[i].hb = i;
    }
    y = vk_chips(c, bx, y, bw, items, 4, 1);
    memset(d, 0, sizeof d);
    d[0].text = "debug log"; d[0].state = 2;
    d[1].text = "Off"; d[1].state = !st->debug; d[1].hk = EB_PH_OPT + 1; d[1].ha = EB_OPT_DEBUG; d[1].hb = 0;
    d[2].text = "On"; d[2].state = st->debug; d[2].hk = EB_PH_OPT + 1; d[2].ha = EB_OPT_DEBUG; d[2].hb = 1;
    return vk_chips(c, bx, y, bw, d, 3, 1);
}

/* ---- cards ---- */
typedef struct { const char *sub; secfn fn; } module;

static double card(const ctx *c, const eb_panel_state *st, double x0, double w, double y0, int sec, const char *key, const module *mods, int nm,
                   const char *status, int fixed)
{
    const eb_theme *th = c->th;
    double x1 = x0 + w, y = y0 + HH;
    int is_open = fixed || (st->open >> sec & 1), i;
    double ys[8];
    char up[32];
    size_t k;
    if (is_open) {
        y += 4;
        for (i = 0; i < nm; i++) {      /* measure: where each module ends */
            ctx d = *c;
            double m0 = y + 6, iy = m0 + 10;
            d.cv = NULL;
            if (mods[i].sub && mods[i].sub[0])
                iy = sub(&d, x0 + 26, w - 52, iy, mods[i].sub);
            iy = mods[i].fn(&d, st, x0 + 26, w - 52, iy) + 2;
            ys[i] = iy;
            y = iy;
        }
        y += 10;
    }
    if (!dry(c)) {
        if (is_open && !fixed)
            vk_frame_bt(c, (x0 + x1) / 2, (y0 + y) / 2, (int)w, (int)(y - y0), 16, 2, th->acc, eb_mix(th->panel, th->acc, 0.16), th->panel, HH);
        else if (is_open)
            vk_frame(c, (x0 + x1) / 2, (y0 + y) / 2, (int)w, (int)(y - y0), 16, th->line, th->panel_hi, th->panel, HH);
        else
            vk_frame(c, (x0 + x1) / 2, (y0 + y) / 2, (int)w, (int)(y - y0), 16, th->line, th->panel_hi, th->panel, (int)(y - y0));
        if (is_open) {
            double yy = y0 + HH + 4;
            for (i = 0; i < nm; i++) {
                double m0 = yy + 6, iy = m0 + 10;
                vk_frame(c, (x0 + x1) / 2, (m0 + ys[i]) / 2, (int)(w - 20), (int)(ys[i] - m0), 12, th->line, th->bg, th->bg, 0);
                if (mods[i].sub && mods[i].sub[0])
                    iy = sub(c, x0 + 26, w - 52, iy, mods[i].sub);
                mods[i].fn(c, st, x0 + 26, w - 52, iy);
                yy = ys[i];
            }
        }
        if (!fixed)
            badge(c, x0 + 26, y0 + HH / 2.0, is_open);
        for (k = 0; key[k] && k < sizeof up - 1; k++)
            up[k] = (char)((key[k] >= 'a' && key[k] <= 'z') ? key[k] - 32 : key[k]);
        up[k] = 0;
        eb_cv_text(c->cv, x0 + (fixed ? 18 : 48), y0 + HH / 2.0, up, EB_FONT_HEAD, is_open ? th->fg : th->txt, EB_ANCHOR_W);
        if (status && status[0])
            eb_cv_text(c->cv, x1 - 18, y0 + HH / 2.0, status, EB_FONT_HEAD, th->acc, EB_ANCHOR_E);
        if (!fixed)
            vk_hit((int)x0, (int)y0, (int)x1, (int)(y0 + HH), EB_PH_SECTION, sec, 0, NULL);
    }
    return y + 14;
}

static double bar(const ctx *c, const eb_panel_state *st, double x0, double w, double y, double (*inner)(const ctx *, const eb_panel_state *, double, double, double))
{
    const eb_theme *th = c->th;
    double x1 = x0 + w, yb = y + HH;
    if (st->advx) {
        ctx d = *c;
        d.cv = NULL;
        yb = inner(&d, st, x0, w, y + HH + 8) - 4;
    }
    if (!dry(c)) {
        if (st->advx)
            vk_frame_bt(c, (x0 + x1) / 2, (y + yb) / 2, (int)w, (int)(yb - y), 16, 2, th->acc, eb_mix(th->panel, th->acc, 0.16), eb_mix(th->bg, th->panel, 0.45), HH);
        else
            vk_frame(c, (x0 + x1) / 2, (y + yb) / 2, (int)w, (int)(yb - y), 16, th->line, th->panel_hi, th->panel, HH);
        if (st->advx)
            inner(c, st, x0, w, y + HH + 8);
        badge(c, x0 + 26, y + HH / 2.0, st->advx);
        eb_cv_text(c->cv, x0 + 48, y + HH / 2.0, "ADVANCED OPTIONS", EB_FONT_HEAD, st->advx ? th->fg : th->txt, EB_ANCHOR_W);
        vk_hit((int)x0, (int)y, (int)x1, (int)(y + HH), EB_PH_SECTION, 100, 0, NULL);
    }
    return yb + 14;
}

static double adv_inner(const ctx *c, const eb_panel_state *st, double x0, double w, double y)
{
    static const module tones[] = {{"Binaural beats", s_binaural}}, aware[] = {{"Time cues", s_cues}},
                        scape[] = {{"Waves", s_waves}, {"Rhythm", s_rhythm}};
    double ax = x0 + 10, aw = w - 20;
    y = card(c, st, ax, aw, y, EB_SEC_TONES, "Tones", tones, 1, st->bin.on ? "ON" : "", 0);
    y = card(c, st, ax, aw, y, EB_SEC_AWARENESS, "Awareness", aware, 1, st->cue_on ? "ON" : "", 0);
    return card(c, st, ax, aw, y, EB_SEC_SOUNDSCAPES, "Soundscapes", scape, 2, (st->sw.on || st->rh.on) ? "ON" : "", 0);
}

/* ---- the timer panel (opens on the left) ---- */
static void checkbox(const ctx *c, double cx, double cy, int on)
{
    const eb_theme *th = c->th;
    eb_layer lay[2];
    eb_rgb ring = on ? th->acc : th->line, fill = on ? th->acc : th->chip;
    if (dry(c))
        return;
    lay[0].rad = 10; lay[0].r = ring.r; lay[0].g = ring.g; lay[0].b = ring.b;
    lay[1].rad = 8.4; lay[1].r = fill.r; lay[1].g = fill.g; lay[1].b = fill.b;
    eb_cv_image_center_free(c->cv, eb_gfx_squircles(20, lay, 2), cx, cy);
    if (on)
        eb_cv_image_center_free(c->cv, eb_gfx_icon("check", 15, th->icon_on.r, th->icon_on.g, th->icon_on.b), cx, cy);
}

/* the dial with the time, the cycle and the buttons */
static double t_dial(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_theme *th = c->th;
    const eb_timer_view *tm = &st->tm;
    const int d = 190, lh = 34;
    double cx = bx + bw / 2, cy = y + 10 + d / 2.0, ys;
    int i;
    if (!dry(c)) {
        double remain = 1.0 - eb_clamp(tm->permille, 0, 1000) / 1000.0;
        uint8_t tr[3] = {th->track.r, th->track.g, th->track.b}, fl[3] = {th->acc.r, th->acc.g, th->acc.b};
        char t[48];
        eb_cv_image_center_free(c->cv, eb_gfx_dial(d, tm->show_numbers ? 10 : d / 2.0, remain, tr, fl), cx, cy);        /* a ring, or a pie that empties */
        if (tm->show_numbers) {
            eb_rgb lit = tm->running ? eb_mix(th->panel, th->acc, 0.62) : eb_mix(th->panel, th->txt, 0.78), ghost = eb_mix(th->panel, th->txt, 0.09);
            uint8_t li[3] = {lit.r, lit.g, lit.b}, gh[3] = {ghost.r, ghost.g, ghost.b};
            eb_cv_image_center_free(c->cv, eb_gfx_lcd(tm->clock, lh, li, gh), cx, cy - 12);
            eb_cv_text(c->cv, cx, cy + 22, eb_pomo_phase_name((eb_phase)tm->phase), EB_FONT_SMALL, th->dim, EB_ANCHOR_C);
            snprintf(t, sizeof t, "session %d of %d", tm->session, tm->vals[EB_POMO_SESSIONS]);
            eb_cv_text(c->cv, cx, cy + 40, t, EB_FONT_SMALL, th->dim, EB_ANCHOR_C);
        }
    }
    ys = y + 10 + d + 14;
    if (!dry(c) && !tm->show_numbers)
        eb_cv_text(c->cv, cx, ys + 2, eb_pomo_phase_name((eb_phase)tm->phase), EB_FONT_SMALL, th->dim, EB_ANCHOR_C);
    if (!tm->show_numbers)
        ys += 18;
    {   /* the cycle: one segment per phase, as long as the phase, the current one lit, the finished ones softer */
        double total = 0, gap = 5, avail = bw - gap * (tm->nphases - 1), x = bx;
        int mins[3] = {tm->vals[EB_POMO_FOCUS], tm->vals[EB_POMO_SHORT], tm->vals[EB_POMO_LONG]};
        for (i = 0; i < tm->nphases; i++)
            total += mins[i % 2 == 0 ? 0 : (i == tm->nphases - 1 ? 2 : 1)];
        for (i = 0; i < tm->nphases && !dry(c); i++) {
            int kind = i % 2 == 0 ? 0 : (i == tm->nphases - 1 ? 2 : 1);
            double w = fmax(8.0, avail * mins[kind] / (total > 0 ? total : 1.0));
            eb_rgb col = i == tm->index ? th->acc : (i < tm->index ? eb_mix(th->acc, th->panel, 0.55) : th->track);
            vk_pill(c, w, 8, col, 1, x + w / 2, ys + 4);
            x += w + gap;
        }
        ys += 8 + 22;
    }
    if (!dry(c)) {                                   /* reset, start/pause, skip */
        vk_button(c, cx - 70, ys + 22, "reset", 0, 16, 0);
        vk_hit((int)(cx - 86), (int)(ys + 6), (int)(cx - 54), (int)(ys + 38), EB_PH_OPT, EB_OPT_POMO_ACT, 2, "Back to the first focus session");
        vk_button(c, cx, ys + 22, tm->running ? "pause" : "play", 0, 22.5, 1);
        vk_hit((int)(cx - 22), (int)(ys), (int)(cx + 22), (int)(ys + 44), EB_PH_OPT, EB_OPT_POMO_ACT, 0, tm->running ? "Pause" : "Start");
        vk_button(c, cx + 70, ys + 22, "skip", 0, 16, 0);
        vk_hit((int)(cx + 54), (int)(ys + 6), (int)(cx + 86), (int)(ys + 38), EB_PH_OPT, EB_OPT_POMO_ACT, 1, "Skip to the next phase");
    }
    return ys + 50;
}

static double stepper(const ctx *c, double bx, double bw, double y, const char *label, int field, int value, const char *unit)
{
    chip it[4];
    char v[24];
    snprintf(v, sizeof v, "%d%s", value, unit);
    memset(it, 0, sizeof it);
    it[0].text = label; it[0].state = 2;
    it[1].text = "\xE2\x88\x92"; it[1].hk = EB_PH_OPT + 1; it[1].ha = EB_OPT_POMO_STEP; it[1].hb = field * 2; it[1].tip = "One less (Shift: 5)";
    it[2].text = v; it[2].state = 2; it[2].hk = EB_PH_OPT + 1; it[2].ha = EB_OPT_POMO_TYPE; it[2].hb = field; it[2].tip = "Click to type a number";
    it[3].text = "+"; it[3].hk = EB_PH_OPT + 1; it[3].ha = EB_OPT_POMO_STEP; it[3].hb = field * 2 + 1; it[3].tip = "One more (Shift: 5)";
    return vk_chips(c, bx, y, bw, it, 4, 0);
}

static double t_durations(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_timer_view *tm = &st->tm;
    y = stepper(c, bx, bw, y, "focus", EB_POMO_FOCUS, tm->vals[EB_POMO_FOCUS], " min");
    y = stepper(c, bx, bw, y, "short break", EB_POMO_SHORT, tm->vals[EB_POMO_SHORT], " min");
    y = stepper(c, bx, bw, y, "long break", EB_POMO_LONG, tm->vals[EB_POMO_LONG], " min");
    y = stepper(c, bx, bw, y, "sessions", EB_POMO_SESSIONS, tm->vals[EB_POMO_SESSIONS], "");
    return row(c, st, bx, bw, y, "start the next phase by itself", EB_OPT_POMO_AUTO, tm->auto_next ? 1 : 0, 0);
}

static double t_sound(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    const eb_timer_view *tm = &st->tm;
    y = row(c, st, bx, bw, y, "show numbers", EB_OPT_POMO_NUMBERS, tm->show_numbers ? 1 : 0, 0);
    y = row(c, st, bx, bw, y, "sound", EB_OPT_POMO_SOUND, idx_of(EB_OPT_POMO_SOUND, tm->sound), 0);
    y = row(c, st, bx, bw, y, "ring until a click", EB_OPT_POMO_REPEAT, tm->repeat ? 1 : 0, 0);
    text(c, bx, y + 2, "Only when the next phase waits for you.", EB_FONT_SMALL, c->th->dim, EB_ANCHOR_W);
    return y + 22;
}

static double t_presets(const ctx *c, const eb_panel_state *st, double bx, double bw, double y)
{
    chip it[2];
    int slot;
    for (slot = 0; slot < 2; slot++) {
        char l[48];
        snprintf(l, sizeof l, "%d   %s", slot + 1, st->tm.preset_text[slot]);
        memset(it, 0, sizeof it);
        it[0].text = l; it[0].hk = EB_PH_OPT + 1; it[0].ha = EB_OPT_POMO_PRESET; it[0].hb = slot * 2; it[0].tip = "Use these durations";
        it[1].text = "Save"; it[1].hk = EB_PH_OPT + 1; it[1].ha = EB_OPT_POMO_PRESET; it[1].hb = slot * 2 + 1; it[1].tip = "Save the current durations here";
        y = vk_chips(c, bx, y, bw, it, 2, 0);
    }
    memset(it, 0, sizeof it);
    it[0].text = "Durations back to 25 / 5 / 15 x 4"; it[0].hk = EB_PH_OPT + 1; it[0].ha = EB_OPT_POMO_ACT; it[0].hb = 3;
    return vk_chips(c, bx, y, bw, it, 1, 0);
}

void eb_panel_timer_view(const eb_pomo *p, eb_timer_view *tv)
{
    int f;
    memset(tv, 0, sizeof *tv);
    tv->on = p->on;
    tv->running = p->cy.running;
    tv->show_numbers = p->show_numbers;
    tv->sound = p->sound;
    tv->repeat = p->sound_repeat;
    tv->auto_next = p->cy.cfg.auto_next;
    for (f = 0; f < EB_POMO_FIELDS; f++)
        tv->vals[f] = eb_pomo_field(p, f);
    tv->phase = eb_cycle_cur_phase(&p->cy);
    tv->index = p->cy.index;
    tv->nphases = eb_cycle_phase_count(&p->cy.cfg);
    tv->session = eb_cycle_session_number(&p->cy);
    tv->permille = eb_cycle_progress_permille(&p->cy);
    eb_pomo_clock(p, tv->clock, sizeof tv->clock);
    eb_pomo_preset_text(&p->presets[0], tv->preset_text[0], sizeof tv->preset_text[0]);
    eb_pomo_preset_text(&p->presets[1], tv->preset_text[1], sizeof tv->preset_text[1]);
}

static double timer_layout(const ctx *c, const eb_panel_state *st, double pcx, double pcw, double y)
{
    const eb_theme *th = c->th;
    const eb_timer_view *tm = &st->tm;
    static const module dial[] = {{"", t_dial}}, dur[] = {{"", t_durations}}, snd[] = {{"", t_sound}}, pre[] = {{"", t_presets}};
    if (!dry(c)) {                                       /* the tick box at the top: off switches every timer function off */
        vk_frame(c, pcx + pcw / 2, y + HH / 2.0, (int)pcw, HH, 16, th->line, th->panel_hi, th->panel, HH);
        checkbox(c, pcx + 26, y + HH / 2.0, tm->on);
        eb_cv_text(c->cv, pcx + 48, y + HH / 2.0, "TIMER FUNCTIONS", EB_FONT_HEAD, tm->on ? th->fg : th->txt, EB_ANCHOR_W);
        vk_hit((int)pcx, (int)y, (int)(pcx + pcw), (int)(y + HH), EB_PH_OPT, EB_OPT_POMO_ON, tm->on ? 0 : 1, "All timer functions on or off");
    }
    y += HH + 14;
    if (!tm->on) {
        text(c, pcx + 8, y + 6, "The timer is off. Tick the box to use it.", EB_FONT_SMALL, th->dim, EB_ANCHOR_W);
        return y + 30;
    }
    y = card(c, st, pcx, pcw, y, EB_SEC_COUNT, "Timer", dial, 1, eb_pomo_phase_name((eb_phase)tm->phase), 1);
    y = card(c, st, pcx, pcw, y, EB_SEC_POMO_DUR, "Durations", dur, 1, "", 0);
    y = card(c, st, pcx, pcw, y, EB_SEC_POMO_SND, "Display and sound", snd, 1, "", 0);
    return card(c, st, pcx, pcw, y, EB_SEC_POMO_PRE, "Presets", pre, 1, "", 0);
}

static double layout(const ctx *c, const eb_panel_state *st)
{
    const double pcx = (st->kind == EB_PANEL_TIMER ? EB_PANEL_MARGIN : 4) + 18, pcw = EB_PANEL_W - EB_PANEL_MARGIN - 18 - 22;       /* the timer panel is the mirror image */
    const int inset = EB_PANEL_MARGIN + 16 - 10;
    double y = 10 + inset;
    const eb_theme *th = c->th;
    if (st->kind == EB_PANEL_TIMER) {
        y = timer_layout(c, st, pcx, pcw, y);
    } else if (st->kind == EB_PANEL_ABOUT) {
        static const module m[] = {{"", a_head}, {"System", a_system}, {"Changelog", a_log}, {"Tools", a_tools}};
        y = card(c, st, pcx, pcw, y, EB_SEC_COUNT, "About", m, 4, "", 1);
    } else if (st->kind == EB_PANEL_SETT) {
        static const module a[] = {{"", s_appearance}}, w[] = {{"", s_window}}, au[] = {{"", s_audio}}, ex[] = {{"", s_export}};
        y = card(c, st, pcx, pcw, y, EB_SEC_APPEARANCE, "Appearance", a, 1, "", 0);
        y = card(c, st, pcx, pcw, y, EB_SEC_WINDOW, "Window", w, 1, "", 0);
        y = card(c, st, pcx, pcw, y, EB_SEC_AUDIO, "Audio", au, 1, "", 0);
        y = card(c, st, pcx, pcw, y, EB_SEC_EXPORT, "Export", ex, 1, "", 0);
        if (!dry(c)) {
            vk_frame(c, pcx + pcw / 2, y + HH / 2.0, (int)pcw, HH, 16, th->line, th->panel_hi, th->panel, HH);
            eb_cv_image_center_free(c->cv, eb_gfx_icon("power", 20, th->red.r, th->red.g, th->red.b), pcx + 26, y + HH / 2.0);
            eb_cv_text(c->cv, pcx + 48, y + HH / 2.0, "QUIT EARBEAR", EB_FONT_HEAD, th->txt, EB_ANCHOR_W);
            vk_hit((int)pcx, (int)y, (int)(pcx + pcw), (int)(y + HH), EB_PH_QUIT, 0, 0, NULL);
        }
        y += HH + 14;
    } else {
        static const module shape[] = {{"Focus band (EQ)", s_focus}, {"Stereo spread", s_stereo}, {"Pitch drift", s_pitch}},
                            var[] = {{"Rotation", s_rotation}, {"Motion", s_motion}};
        y = card(c, st, pcx, pcw, y, EB_SEC_SHAPE, "Shape", shape, 3, "", 0);
        y = card(c, st, pcx, pcw, y, EB_SEC_VARIATION, "Variation", var, 2, (st->cycle || st->anim.on) ? "ON" : "", 0);
        y = bar(c, st, pcx, pcw, y, adv_inner);
    }
    return y;
}

int eb_panel_height(const eb_text_ops *text, const eb_panel_state *st)
{
    eb_canvas *meas;
    ctx c;
    double y;
    int total;
    meas = eb_cv_new(1, 1, text);
    if (!meas)
        return 0;
    c.cv = NULL; c.meas = meas; c.th = st->th;
    y = layout(&c, st);
    eb_cv_free(meas);
    total = (int)(y + 16 + EB_PANEL_MARGIN);
    return total > st->main_h ? total : st->main_h;
}

int eb_panel_draw(eb_canvas *cv, eb_panel_state *st)
{
    ctx c;
    int total = cv->h;
    const eb_theme *th = st->th;
    eb_rgb back = eb_mix(th->bg, th->panel, 0.4);
    c.cv = cv; c.meas = cv; c.th = th;
    eb_cv_fill(cv, th->bg);
    eb_vk.hits = st->hits; eb_vk.max = st->max_hits; eb_vk.n = 0;
    vk_frame_bt(&c, (st->kind == EB_PANEL_TIMER ? EB_PANEL_MARGIN + EB_PANEL_W - 4 : 4 + EB_PANEL_W - EB_PANEL_MARGIN) / 2.0, total / 2.0, EB_PANEL_W - 4 - EB_PANEL_MARGIN, total - 2 * EB_PANEL_MARGIN, 18, 1.0, th->line, back, back, 0);
    layout(&c, st);
    vk_ripples(&c, st->fx, st->n_fx, 0, 0);
    st->n_hits = eb_vk.n;
    eb_vk.hits = NULL;
    return total;
}

/* The opening animation: the finished panel is shown through a window that grows from its button. It is applied on the picture the user sees
 * (ox, oy: where the panel's top left corner is on that picture), so the panel itself is drawn once and not on every frame. */
void eb_panel_grow_mask(eb_canvas *cv, const eb_panel_state *st, int ox, int oy, int total)
{
    const eb_theme *th = st->th;
    const double pw = EB_PANEL_W, lft = st->kind == EB_PANEL_TIMER, t0 = st->grow_oy - 15, t1 = EB_PANEL_MARGIN, b0 = st->grow_oy + 15,
                 b1 = st->main_h - EB_PANEL_MARGIN, e = eb_clamp(st->grow_e, 0.0, 2.0),
                 l0 = lft ? pw - 34 : 4, r0 = lft ? pw - 4 : 34, l1 = lft ? EB_PANEL_MARGIN : 4, r1 = lft ? pw - 4 : pw - EB_PANEL_MARGIN;
    int x0 = (int)(l0 + (l1 - l0) * e), y0 = (int)(t0 + (t1 - t0) * e), x1 = (int)(r0 + (r1 - r0) * e), y1 = (int)(b0 + (b1 - b0) * e);
    int rects[4][4], n = 0, i;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)pw - 1) x1 = (int)pw - 1;
    if (y1 > total - 1) y1 = total - 1;
    if (y0 > 0) { rects[n][0] = 0; rects[n][1] = 0; rects[n][2] = (int)pw - 1; rects[n][3] = y0 - 1; n++; }
    if (y1 < total - 1) { rects[n][0] = 0; rects[n][1] = y1 + 1; rects[n][2] = (int)pw - 1; rects[n][3] = total - 1; n++; }
    if (x0 > 0) { rects[n][0] = 0; rects[n][1] = y0; rects[n][2] = x0 - 1; rects[n][3] = y1; n++; }
    if (x1 < (int)pw - 1) { rects[n][0] = x1 + 1; rects[n][1] = y0; rects[n][2] = (int)pw - 1; rects[n][3] = y1; n++; }
    for (i = 0; i < n; i++) {
        int ya = rects[i][1] + oy, yb = rects[i][3] + oy;
        if (ya < 0) ya = 0;
        if (yb > cv->h - 1) yb = cv->h - 1;
        if (ya <= yb)
            eb_cv_rect(cv, rects[i][0] + ox, ya, rects[i][2] + ox, yb, th->bg, th->bg);
    }
}
