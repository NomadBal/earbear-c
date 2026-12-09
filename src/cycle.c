/* SPDX-License-Identifier: GPL-3.0-or-later */
/* cycle.c - see cycle.h */
#include "cycle.h"

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void eb_cycle_cfg_defaults(eb_cycle_cfg *cfg)
{
    cfg->focus_min = 25;
    cfg->short_min = 5;
    cfg->long_min = 15;
    cfg->sessions = 4;
    cfg->auto_next = 1;
}

void eb_cycle_cfg_clamp(eb_cycle_cfg *cfg)
{
    cfg->focus_min = clampi(cfg->focus_min, EB_CY_FOCUS_MIN, EB_CY_FOCUS_MAX);
    cfg->short_min = clampi(cfg->short_min, EB_CY_SHORT_MIN, EB_CY_SHORT_MAX);
    cfg->long_min = clampi(cfg->long_min, EB_CY_LONG_MIN, EB_CY_LONG_MAX);
    cfg->sessions = clampi(cfg->sessions, EB_CY_SESS_MIN, EB_CY_SESS_MAX);
    cfg->auto_next = cfg->auto_next ? 1 : 0;
}

int eb_cycle_cfg_equal(const eb_cycle_cfg *a, const eb_cycle_cfg *b)
{
    return a->focus_min == b->focus_min && a->short_min == b->short_min && a->long_min == b->long_min &&
           a->sessions == b->sessions && a->auto_next == b->auto_next;
}

int eb_cycle_phase_count(const eb_cycle_cfg *cfg)
{
    return 2 * cfg->sessions;
}

eb_phase eb_cycle_phase_at(const eb_cycle_cfg *cfg, int index)
{
    if (index % 2 == 0)
        return EB_PHASE_FOCUS;
    return index == eb_cycle_phase_count(cfg) - 1 ? EB_PHASE_LONG : EB_PHASE_SHORT;
}

int64_t eb_cycle_phase_ms(const eb_cycle_cfg *cfg, eb_phase phase)
{
    int minutes = phase == EB_PHASE_FOCUS ? cfg->focus_min : (phase == EB_PHASE_SHORT ? cfg->short_min : cfg->long_min);
    return (int64_t)minutes * 60 * 1000;
}

eb_phase eb_cycle_cur_phase(const eb_cycle *c)
{
    return eb_cycle_phase_at(&c->cfg, c->index);
}

eb_phase eb_cycle_next_phase(const eb_cycle *c)
{
    return eb_cycle_phase_at(&c->cfg, (c->index + 1) % eb_cycle_phase_count(&c->cfg));
}

int64_t eb_cycle_duration_ms(const eb_cycle *c)
{
    return eb_cycle_phase_ms(&c->cfg, eb_cycle_cur_phase(c));
}

int64_t eb_cycle_elapsed_ms(const eb_cycle *c)
{
    int64_t e = eb_cycle_duration_ms(c) - c->remaining_ms;
    return e < 0 ? 0 : e;
}

int eb_cycle_progress_permille(const eb_cycle *c)
{
    int64_t d = eb_cycle_duration_ms(c);
    if (d <= 0)
        return 0;
    int64_t p = eb_cycle_elapsed_ms(c) * 1000 / d;
    return p > 1000 ? 1000 : (int)p;
}

int eb_cycle_session_number(const eb_cycle *c)
{
    return c->index / 2 + 1;
}

void eb_cycle_init(eb_cycle *c, const eb_cycle_cfg *cfg)
{
    c->cfg = *cfg;
    eb_cycle_cfg_clamp(&c->cfg);
    c->index = 0;
    c->running = 0;
    c->remaining_ms = eb_cycle_duration_ms(c);
}

void eb_cycle_start(eb_cycle *c)
{
    c->running = 1;
}

void eb_cycle_pause(eb_cycle *c)
{
    c->running = 0;
}

void eb_cycle_toggle(eb_cycle *c)
{
    c->running = !c->running;
}

void eb_cycle_reset(eb_cycle *c)
{
    c->index = 0;
    c->running = 0;
    c->remaining_ms = eb_cycle_duration_ms(c);
}

static void advance(eb_cycle *c)
{
    c->index = (c->index + 1) % eb_cycle_phase_count(&c->cfg);
    c->remaining_ms = eb_cycle_duration_ms(c);
}

void eb_cycle_skip(eb_cycle *c)
{
    advance(c);
}

int eb_cycle_tick(eb_cycle *c, int64_t dt, eb_phase *last_done)
{
    int done = 0;
    int guard = 0;

    if (!c->running || dt <= 0)
        return 0;
    while (dt >= c->remaining_ms) {
        if (++guard > 10000) { /* absurd step (days): drop the rest instead of looping for ever */
            dt = 0;
            break;
        }
        dt -= c->remaining_ms;
        if (last_done)
            *last_done = eb_cycle_cur_phase(c);
        done++;
        advance(c);
        if (!c->cfg.auto_next) {
            c->running = 0;
            return done;
        }
    }
    c->remaining_ms -= dt;
    return done;
}

void eb_cycle_apply_cfg(eb_cycle *c, const eb_cycle_cfg *cfg)
{
    eb_cycle_cfg n = *cfg;
    eb_cycle_cfg_clamp(&n);

    int64_t elapsed = eb_cycle_elapsed_ms(c);
    eb_phase old_kind = eb_cycle_cur_phase(c);

    c->cfg = n;
    if (c->index >= eb_cycle_phase_count(&n)) {
        c->index = 0;
        c->remaining_ms = eb_cycle_duration_ms(c);
        return;
    }
    if (eb_cycle_cur_phase(c) != old_kind) {
        c->remaining_ms = eb_cycle_duration_ms(c);
        return;
    }
    c->remaining_ms = eb_cycle_duration_ms(c) - elapsed;
    if (c->remaining_ms < 0)
        c->remaining_ms = 0; /* the phase ends on the next tick */
}
