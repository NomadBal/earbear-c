/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "eb.h"
#include "pomo.h"

void eb_pomo_defaults(eb_pomo *p)
{
    eb_cycle_cfg c;
    eb_cycle_cfg_defaults(&c);
    c.auto_next = 1;
    eb_cycle_apply_cfg(&p->cy, &c);
}

void eb_pomo_init(eb_pomo *p)
{
    eb_cycle_cfg c;
    memset(p, 0, sizeof *p);
    p->feature = 1;
    p->on = 1;
    p->show_numbers = 1;
    p->sound = EB_SND_DING;
    eb_cycle_cfg_defaults(&c);
    eb_cycle_init(&p->cy, &c);
    p->presets[0] = c;
    p->presets[1].focus_min = 50; p->presets[1].short_min = 10; p->presets[1].long_min = 30; p->presets[1].sessions = 3; p->presets[1].auto_next = 1;
}

int eb_pomo_active(const eb_pomo *p) { return p->feature && p->on; }

int eb_pomo_tick(eb_pomo *p, double dt_s, eb_phase *done)
{
    double ms;
    int64_t whole;
    if (!eb_pomo_active(p) || !p->cy.running || !(dt_s > 0.0) || dt_s > 2.0)        /* NaN fails the test too */
        return 0;
    ms = dt_s * 1000.0 + p->carry_ms;
    whole = (int64_t)ms;
    p->carry_ms = ms - (double)whole;
    return eb_cycle_tick(&p->cy, whole, done);
}

void eb_pomo_toggle(eb_pomo *p) { if (eb_pomo_active(p)) eb_cycle_toggle(&p->cy); }
void eb_pomo_skip(eb_pomo *p) { if (eb_pomo_active(p)) eb_cycle_skip(&p->cy); }
void eb_pomo_reset(eb_pomo *p) { eb_cycle_reset(&p->cy); p->carry_ms = 0; }

void eb_pomo_set_feature(eb_pomo *p, int on)
{
    p->feature = on != 0;
    if (!p->feature)
        eb_pomo_reset(p);
}

void eb_pomo_set_on(eb_pomo *p, int on)
{
    p->on = on != 0;
    if (!p->on)
        eb_pomo_reset(p);
}

int eb_pomo_field(const eb_pomo *p, int f)
{
    const eb_cycle_cfg *c = &p->cy.cfg;
    return f == EB_POMO_FOCUS ? c->focus_min : (f == EB_POMO_SHORT ? c->short_min : (f == EB_POMO_LONG ? c->long_min : c->sessions));
}

void eb_pomo_set_field(eb_pomo *p, int f, double v)
{
    eb_cycle_cfg c = p->cy.cfg;
    int n = (int)eb_clamp(nearbyint(v), -1000000, 1000000);       /* the cycle clamps to its own limits; this only keeps the cast safe */
    if (f == EB_POMO_FOCUS) c.focus_min = n;
    else if (f == EB_POMO_SHORT) c.short_min = n;
    else if (f == EB_POMO_LONG) c.long_min = n;
    else if (f == EB_POMO_SESSIONS) c.sessions = n;
    else return;
    eb_cycle_apply_cfg(&p->cy, &c);
}

void eb_pomo_step_field(eb_pomo *p, int f, int delta)
{
    if (f >= 0 && f < EB_POMO_FIELDS)
        eb_pomo_set_field(p, f, (double)eb_pomo_field(p, f) + eb_clamp(delta, -1000, 1000));
}

void eb_pomo_set_auto(eb_pomo *p, int on)
{
    eb_cycle_cfg c = p->cy.cfg;
    c.auto_next = on != 0;
    eb_cycle_apply_cfg(&p->cy, &c);
}

void eb_pomo_set_sound(eb_pomo *p, int s) { p->sound = (int)eb_clamp(s, 0, 2); }

void eb_pomo_load_preset(eb_pomo *p, int slot)
{
    if (slot >= 0 && slot < 2)
        eb_cycle_apply_cfg(&p->cy, &p->presets[slot]);
}

void eb_pomo_save_preset(eb_pomo *p, int slot)
{
    if (slot >= 0 && slot < 2)
        p->presets[slot] = p->cy.cfg;
}

void eb_pomo_clock(const eb_pomo *p, char *out, size_t cap)
{
    int64_t s = (p->cy.remaining_ms + 999) / 1000;              /* a started second still shows */
    if (s < 0) s = 0;
    if (s >= 6000)
        snprintf(out, cap, "%d:%02d:%02d", (int)(s / 3600), (int)(s % 3600 / 60), (int)(s % 60));
    else
        snprintf(out, cap, "%02d:%02d", (int)(s / 60), (int)(s % 60));
}

const char *eb_pomo_phase_name(eb_phase ph) { return ph == EB_PHASE_FOCUS ? "FOCUS" : (ph == EB_PHASE_SHORT ? "SHORT BREAK" : "LONG BREAK"); }

void eb_pomo_preset_text(const eb_cycle_cfg *c, char *out, size_t cap)
{
    snprintf(out, cap, "%d / %d / %d x %d", c->focus_min, c->short_min, c->long_min, c->sessions);
}

/* ---- settings.ini ---- */
static int cfg_key(eb_cycle_cfg *c, const char *k, double v)
{
    int n = (int)eb_clamp(nearbyint(v), -1000000, 1000000);
    if (!strcmp(k, "focus")) c->focus_min = n;
    else if (!strcmp(k, "short")) c->short_min = n;
    else if (!strcmp(k, "long")) c->long_min = n;
    else if (!strcmp(k, "sessions")) c->sessions = n;
    else if (!strcmp(k, "auto")) c->auto_next = v != 0;
    else return 0;
    eb_cycle_cfg_clamp(c);
    return 1;
}

int eb_pomo_set_key(eb_pomo *p, const char *k, double v)
{
    if (!strcmp(k, "feature")) p->feature = v != 0;
    else if (!strcmp(k, "on")) p->on = v != 0;
    else if (!strcmp(k, "numbers")) p->show_numbers = v != 0;
    else if (!strcmp(k, "sound")) eb_pomo_set_sound(p, (int)eb_clamp(v, 0, 2));
    else if (!strcmp(k, "repeat")) p->sound_repeat = v != 0;
    else if (!strncmp(k, "p1_", 3)) return cfg_key(&p->presets[0], k + 3, v);
    else if (!strncmp(k, "p2_", 3)) return cfg_key(&p->presets[1], k + 3, v);
    else {
        eb_cycle_cfg c = p->cy.cfg;
        if (!cfg_key(&c, k, v))
            return 0;
        eb_cycle_init(&p->cy, &c);                              /* at load time: start from the saved durations, stopped */
    }
    return 1;
}

size_t eb_pomo_format(const eb_pomo *p, char *buf, size_t cap)
{
    const eb_cycle_cfg *c = &p->cy.cfg, *a = &p->presets[0], *b = &p->presets[1];
    int n = snprintf(buf, cap,
                     "pomo_feature=%d\npomo_on=%d\npomo_focus=%d\npomo_short=%d\npomo_long=%d\npomo_sessions=%d\npomo_auto=%d\npomo_numbers=%d\n"
                     "pomo_sound=%d\npomo_repeat=%d\n"
                     "pomo_p1_focus=%d\npomo_p1_short=%d\npomo_p1_long=%d\npomo_p1_sessions=%d\npomo_p1_auto=%d\n"
                     "pomo_p2_focus=%d\npomo_p2_short=%d\npomo_p2_long=%d\npomo_p2_sessions=%d\npomo_p2_auto=%d\n",
                     p->feature, p->on, c->focus_min, c->short_min, c->long_min, c->sessions, c->auto_next, p->show_numbers, p->sound, p->sound_repeat,
                     a->focus_min, a->short_min, a->long_min, a->sessions, a->auto_next, b->focus_min, b->short_min, b->long_min, b->sessions, b->auto_next);
    return n < 0 || (size_t)n >= cap ? 0 : (size_t)n;
}
