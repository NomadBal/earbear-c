/* SPDX-License-Identifier: GPL-3.0-or-later */
/* cycle.h - pure Pomodoro cycle logic (from TimerBear; no Windows code, unit-tested on Linux).
 *
 * A cycle is: focus, short break, focus, short break, ... focus, long break.
 * With N sessions there are 2*N phases, numbered by "index":
 *   even index = focus, odd index = short break, except the last index = long break.
 * Time is kept in milliseconds; the caller feeds elapsed time into eb_cycle_tick().
 */
#ifndef EB_CYCLE_H
#define EB_CYCLE_H

#include <stdint.h>

typedef enum { EB_PHASE_FOCUS = 0, EB_PHASE_SHORT = 1, EB_PHASE_LONG = 2 } eb_phase;

/* Limits (minutes / count). Anything outside is clamped. */
#define EB_CY_FOCUS_MIN 1
#define EB_CY_FOCUS_MAX 180
#define EB_CY_SHORT_MIN 1
#define EB_CY_SHORT_MAX 60
#define EB_CY_LONG_MIN 1
#define EB_CY_LONG_MAX 120
#define EB_CY_SESS_MIN 1
#define EB_CY_SESS_MAX 12

typedef struct {
    int focus_min;
    int short_min;
    int long_min;
    int sessions;  /* focus sessions per cycle */
    int auto_next; /* 1 = next phase starts by itself, 0 = wait for the user */
} eb_cycle_cfg;

typedef struct {
    eb_cycle_cfg cfg;
    int index;             /* 0 .. 2*sessions-1 */
    int64_t remaining_ms;  /* time left in the current phase */
    int running;           /* 1 while the clock is ticking */
} eb_cycle;

void eb_cycle_cfg_defaults(eb_cycle_cfg *cfg);
void eb_cycle_cfg_clamp(eb_cycle_cfg *cfg);
int eb_cycle_cfg_equal(const eb_cycle_cfg *a, const eb_cycle_cfg *b);

int eb_cycle_phase_count(const eb_cycle_cfg *cfg);                 /* 2 * sessions */
eb_phase eb_cycle_phase_at(const eb_cycle_cfg *cfg, int index);       /* kind of phase at index */
int64_t eb_cycle_phase_ms(const eb_cycle_cfg *cfg, eb_phase phase);   /* duration of a phase kind */

void eb_cycle_init(eb_cycle *c, const eb_cycle_cfg *cfg);             /* stopped, at the start of focus 1 */
eb_phase eb_cycle_cur_phase(const eb_cycle *c);
eb_phase eb_cycle_next_phase(const eb_cycle *c);                     /* phase after the current one (wraps) */
int64_t eb_cycle_duration_ms(const eb_cycle *c);                  /* length of the current phase */
int64_t eb_cycle_elapsed_ms(const eb_cycle *c);
int eb_cycle_progress_permille(const eb_cycle *c);                /* 0..1000, elapsed share of the phase */
int eb_cycle_session_number(const eb_cycle *c);                   /* 1-based focus session the phase belongs to */

void eb_cycle_start(eb_cycle *c);
void eb_cycle_pause(eb_cycle *c);
void eb_cycle_toggle(eb_cycle *c);
void eb_cycle_reset(eb_cycle *c);                                 /* back to focus 1, stopped, full time */
void eb_cycle_skip(eb_cycle *c);                                  /* jump to the next phase, keep running state */

/* Feed elapsed milliseconds. Returns how many phases finished (can be >1 after a big step with
 * auto_next on). *last_done (optional) gets the kind of the last phase that finished.
 * With auto_next off the clock stops at the start of the next phase and waits for eb_cycle_start(). */
int eb_cycle_tick(eb_cycle *c, int64_t dt_ms, eb_phase *last_done);

/* Apply new settings while keeping the elapsed time of the current phase when its kind is unchanged. */
void eb_cycle_apply_cfg(eb_cycle *c, const eb_cycle_cfg *cfg);

#endif
