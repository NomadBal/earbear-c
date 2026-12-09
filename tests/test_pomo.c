/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests of the Pomodoro modules: cycle.c and pomo_sound.c (ported from TimerBear's tests), then pomo.c (the state inside EarBear). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/pomo.h"
#include "../src/settings.h"

static int g_fail = 0, g_run = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        g_run++;                                                                    \
        if (!(cond)) {                                                              \
            g_fail++;                                                               \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                  \
        }                                                                           \
    } while (0)

#define MIN(x) ((int64_t)(x) * 60 * 1000)

static void test_sequence(void)
{
    eb_cycle_cfg cfg;
    eb_cycle c;
    const eb_phase want[8] = {EB_PHASE_FOCUS, EB_PHASE_SHORT, EB_PHASE_FOCUS, EB_PHASE_SHORT, EB_PHASE_FOCUS, EB_PHASE_SHORT, EB_PHASE_FOCUS, EB_PHASE_LONG};
    int i;

    eb_cycle_cfg_defaults(&cfg);
    eb_cycle_init(&c, &cfg);
    CHECK(eb_cycle_phase_count(&cfg) == 8);
    for (i = 0; i < 8; i++)
        CHECK(eb_cycle_phase_at(&cfg, i) == want[i]);
    CHECK(eb_cycle_cur_phase(&c) == EB_PHASE_FOCUS);
    CHECK(eb_cycle_next_phase(&c) == EB_PHASE_SHORT);
    CHECK(c.remaining_ms == MIN(25));
    CHECK(!c.running);
    CHECK(eb_cycle_session_number(&c) == 1);

    cfg.sessions = 1; /* focus, long break */
    eb_cycle_init(&c, &cfg);
    CHECK(eb_cycle_phase_count(&cfg) == 2);
    CHECK(eb_cycle_phase_at(&cfg, 1) == EB_PHASE_LONG);
    CHECK(eb_cycle_next_phase(&c) == EB_PHASE_LONG);
}

static void test_manual_mode(void)
{
    eb_cycle_cfg cfg;
    eb_cycle c;
    eb_phase last = EB_PHASE_LONG;

    eb_cycle_cfg_defaults(&cfg);
    cfg.auto_next = 0;
    eb_cycle_init(&c, &cfg);
    eb_cycle_start(&c);
    CHECK(eb_cycle_tick(&c, MIN(10), &last) == 0);
    CHECK(c.remaining_ms == MIN(15));
    CHECK(eb_cycle_progress_permille(&c) == 400);
    CHECK(eb_cycle_tick(&c, MIN(15), &last) == 1); /* exactly the end */
    CHECK(last == EB_PHASE_FOCUS);
    CHECK(c.index == 1);
    CHECK(!c.running); /* waits for the user */
    CHECK(c.remaining_ms == MIN(5));
    CHECK(eb_cycle_tick(&c, MIN(99), &last) == 0); /* stopped: time does not move */
    CHECK(c.remaining_ms == MIN(5));
    eb_cycle_start(&c);
    CHECK(eb_cycle_tick(&c, MIN(100), &last) == 1); /* leftover is dropped in manual mode */
    CHECK(last == EB_PHASE_SHORT && c.index == 2 && !c.running && c.remaining_ms == MIN(25));
}

static void test_auto_mode(void)
{
    eb_cycle_cfg cfg;
    eb_cycle c;
    eb_phase last = EB_PHASE_FOCUS;

    eb_cycle_cfg_defaults(&cfg);
    eb_cycle_init(&c, &cfg);
    eb_cycle_start(&c);
    CHECK(eb_cycle_tick(&c, MIN(26), &last) == 1); /* focus ends, 1 min of the break is already gone */
    CHECK(last == EB_PHASE_FOCUS && c.index == 1 && c.running);
    CHECK(c.remaining_ms == MIN(4));

    /* a whole cycle in one go: 4*25 + 3*5 + 15 = 130 min, we are 1 min into the first break */
    eb_cycle_init(&c, &cfg);
    eb_cycle_start(&c);
    CHECK(eb_cycle_tick(&c, MIN(130), &last) == 8);
    CHECK(last == EB_PHASE_LONG);
    CHECK(c.index == 0 && c.running && c.remaining_ms == MIN(25)); /* wrapped to the start */

    eb_cycle_init(&c, &cfg);
    eb_cycle_start(&c);
    CHECK(eb_cycle_tick(&c, MIN(131), &last) == 8 && c.remaining_ms == MIN(24));

    /* absurd step must terminate and keep a sane state */
    eb_cycle_init(&c, &cfg);
    eb_cycle_start(&c);
    eb_cycle_tick(&c, (int64_t)1 << 50, &last);
    CHECK(c.remaining_ms > 0 && c.remaining_ms <= MIN(25) && c.index >= 0 && c.index < 8);
}

static void test_pause_reset_skip(void)
{
    eb_cycle_cfg cfg;
    eb_cycle c;

    eb_cycle_cfg_defaults(&cfg);
    eb_cycle_init(&c, &cfg);
    eb_cycle_toggle(&c);
    CHECK(c.running);
    eb_cycle_tick(&c, MIN(3), NULL);
    eb_cycle_toggle(&c);
    CHECK(!c.running);
    eb_cycle_tick(&c, MIN(3), NULL);
    CHECK(c.remaining_ms == MIN(22));
    eb_cycle_skip(&c);
    CHECK(c.index == 1 && c.remaining_ms == MIN(5));
    eb_cycle_reset(&c);
    CHECK(c.index == 0 && !c.running && c.remaining_ms == MIN(25));
    CHECK(eb_cycle_tick(&c, 0, NULL) == 0);
    CHECK(eb_cycle_tick(&c, -5, NULL) == 0);
}

static void test_clamp_and_apply(void)
{
    eb_cycle_cfg cfg, n;
    eb_cycle c;

    cfg.focus_min = 0;
    cfg.short_min = 999;
    cfg.long_min = -4;
    cfg.sessions = 100;
    cfg.auto_next = 7;
    eb_cycle_cfg_clamp(&cfg);
    CHECK(cfg.focus_min == EB_CY_FOCUS_MIN && cfg.short_min == EB_CY_SHORT_MAX && cfg.long_min == EB_CY_LONG_MIN);
    CHECK(cfg.sessions == EB_CY_SESS_MAX && cfg.auto_next == 1);

    eb_cycle_cfg_defaults(&cfg);
    eb_cycle_init(&c, &cfg);
    eb_cycle_start(&c);
    eb_cycle_tick(&c, MIN(10), NULL); /* 10 min elapsed of 25 */
    n = cfg;
    n.focus_min = 30; /* lengthen: elapsed stays 10, so 20 left */
    eb_cycle_apply_cfg(&c, &n);
    CHECK(c.remaining_ms == MIN(20) && c.running);
    n.focus_min = 5; /* shorter than elapsed: ends on next tick */
    eb_cycle_apply_cfg(&c, &n);
    CHECK(c.remaining_ms == 0);
    CHECK(eb_cycle_tick(&c, 1, NULL) == 1);

    eb_cycle_cfg_defaults(&cfg);
    eb_cycle_init(&c, &cfg);
    c.index = 7; /* long break */
    c.remaining_ms = MIN(15);
    n = cfg;
    n.sessions = 2; /* only 4 phases now: index 7 no longer exists */
    eb_cycle_apply_cfg(&c, &n);
    CHECK(c.index == 0 && c.remaining_ms == MIN(25));

    eb_cycle_cfg_defaults(&cfg);
    eb_cycle_init(&c, &cfg);
    c.index = 3; /* short break; with 2 sessions index 3 becomes the long break */
    c.remaining_ms = MIN(2);
    n = cfg;
    n.sessions = 2;
    eb_cycle_apply_cfg(&c, &n);
    CHECK(eb_cycle_cur_phase(&c) == EB_PHASE_LONG && c.remaining_ms == MIN(15));
}

static void test_sound(void)
{
    static uint8_t wav[300000];
    static int16_t pcm[EB_SND_MAX_SAMPLES];
    int kind;

    for (kind = EB_SND_DING; kind <= EB_SND_PLIP; kind++) {
        size_t n = eb_pomo_sound_render(kind, pcm, EB_SND_MAX_SAMPLES), i, nz = 0, tail_nz = 0, wl;
        int peak = 0;

        CHECK(n > EB_SND_RATE && n <= EB_SND_MAX_SAMPLES); /* longer than 1 s, fits the buffer */
        for (i = 0; i < n; i++) {
            int a = pcm[i] < 0 ? -pcm[i] : pcm[i];
            if (a > peak)
                peak = a;
            if (a > 100)
                nz++;
        }
        CHECK(peak > 3000);                                /* audible */
        CHECK(peak <= (int)(EB_SND_PEAK * 32767.0) + 1);    /* never above the safety cap */
        CHECK(nz > 2000);
        CHECK(pcm[0] > -200 && pcm[0] < 200); /* starts quiet: no click */
        for (i = n - EB_SND_RATE / 2; i < n; i++)             /* last half second is silence (loop gap) */
            tail_nz += pcm[i] != 0;
        CHECK(tail_nz == 0);

        wl = eb_pomo_sound_wav(kind, wav, sizeof wav);
        CHECK(wl == 44 + n * 2);
        CHECK(!memcmp(wav, "RIFF", 4) && !memcmp(wav + 8, "WAVEfmt ", 8) && !memcmp(wav + 36, "data", 4));
        CHECK(wav[22] == 1 && wav[24] == (EB_SND_RATE & 255) && wav[25] == ((EB_SND_RATE >> 8) & 255)); /* mono, rate */
        CHECK((size_t)wav[40] + ((size_t)wav[41] << 8) + ((size_t)wav[42] << 16) == n * 2);
        CHECK(eb_pomo_sound_wav(kind, wav, 100) == 0); /* too small a buffer */
    }
    CHECK(eb_pomo_sound_render(EB_SND_OFF, pcm, EB_SND_MAX_SAMPLES) == 0);
    CHECK(eb_pomo_sound_render(7, pcm, EB_SND_MAX_SAMPLES) == 0);
    CHECK(eb_pomo_sound_render(EB_SND_DING, pcm, 1000) == 0);
}


static void test_pomo_state(void)
{
    eb_pomo p;
    eb_phase done = EB_PHASE_LONG;
    char t[32], buf[1500];
    eb_prefs a, b;
    eb_app app;
    int i, n;
    eb_pomo_init(&p);
    CHECK(p.feature && p.on && p.show_numbers && p.sound == EB_SND_DING && !p.cy.running);
    eb_pomo_clock(&p, t, sizeof t);
    CHECK(!strcmp(t, "25:00"));
    CHECK(eb_pomo_tick(&p, 1.0, &done) == 0 && p.cy.remaining_ms == MIN(25));          /* stopped: nothing counts */
    eb_pomo_toggle(&p);
    CHECK(p.cy.running);
    CHECK(eb_pomo_tick(&p, 0.0461, &done) == 0);
    for (i = 0; i < 1000; i++) eb_pomo_tick(&p, 0.0463, &done);                          /* 46.3 s in 46.3 ms steps: the carry keeps the sum exact */
    CHECK(llabs((long long)(MIN(25) - p.cy.remaining_ms) - 46346LL) <= 1);
    CHECK(eb_pomo_tick(&p, 5.0, &done) == 0 && llabs((long long)(MIN(25) - p.cy.remaining_ms) - 46346LL) <= 1);   /* a step over 2 s is a sleep: not counted */
    CHECK(eb_pomo_tick(&p, NAN, &done) == 0 && eb_pomo_tick(&p, -1.0, &done) == 0 && eb_pomo_tick(&p, INFINITY, &done) == 0);
    /* an ending phase is reported with its kind */
    eb_pomo_set_field(&p, EB_POMO_FOCUS, 1);
    p.cy.remaining_ms = 500;
    CHECK(eb_pomo_tick(&p, 0.6, &done) == 1 && done == EB_PHASE_FOCUS && eb_cycle_cur_phase(&p.cy) == EB_PHASE_SHORT);
    /* fields */
    eb_pomo_step_field(&p, EB_POMO_SESSIONS, 100);
    CHECK(eb_pomo_field(&p, EB_POMO_SESSIONS) == EB_CY_SESS_MAX);
    eb_pomo_step_field(&p, EB_POMO_SHORT, -1000);
    CHECK(eb_pomo_field(&p, EB_POMO_SHORT) == EB_CY_SHORT_MIN);
    eb_pomo_set_field(&p, EB_POMO_FOCUS, NAN);
    CHECK(eb_pomo_field(&p, EB_POMO_FOCUS) >= EB_CY_FOCUS_MIN && eb_pomo_field(&p, EB_POMO_FOCUS) <= EB_CY_FOCUS_MAX);
    eb_pomo_set_field(&p, 99, 5);                                                          /* an unknown field changes nothing */
    eb_pomo_defaults(&p);
    CHECK(eb_pomo_field(&p, EB_POMO_FOCUS) == 25 && eb_pomo_field(&p, EB_POMO_SESSIONS) == 4 && p.cy.cfg.auto_next);
    /* presets */
    eb_pomo_load_preset(&p, 1);
    CHECK(eb_pomo_field(&p, EB_POMO_FOCUS) == 50 && eb_pomo_field(&p, EB_POMO_SESSIONS) == 3);
    eb_pomo_set_field(&p, EB_POMO_FOCUS, 40);
    eb_pomo_save_preset(&p, 0);
    CHECK(p.presets[0].focus_min == 40 && p.presets[1].focus_min == 50);
    eb_pomo_load_preset(&p, 7);                                                            /* a bad slot is ignored */
    eb_pomo_preset_text(&p.presets[1], t, sizeof t);
    CHECK(!strcmp(t, "50 / 10 / 30 x 3"));
    /* switches */
    eb_pomo_toggle(&p);
    eb_pomo_set_on(&p, 0);
    CHECK(!p.cy.running && !eb_pomo_active(&p));
    eb_pomo_toggle(&p);
    CHECK(!p.cy.running);                                                                  /* inactive: the buttons do nothing */
    eb_pomo_set_on(&p, 1);
    eb_pomo_toggle(&p);
    eb_pomo_set_feature(&p, 0);
    CHECK(!p.cy.running && !eb_pomo_active(&p) && p.on);
    /* clock text */
    eb_pomo_set_feature(&p, 1);
    eb_pomo_set_field(&p, EB_POMO_FOCUS, 100);
    eb_pomo_reset(&p);
    eb_pomo_clock(&p, t, sizeof t);
    CHECK(!strcmp(t, "1:40:00"));
    p.cy.remaining_ms = 1;
    eb_pomo_clock(&p, t, sizeof t);
    CHECK(!strcmp(t, "00:01"));                                                            /* a started second still shows */
    CHECK(!strcmp(eb_pomo_phase_name(EB_PHASE_LONG), "LONG BREAK"));
    /* settings.ini round trip, and hostile values */
    eb_prefs_default(&a);
    eb_pomo_set_field(&a.pomo, EB_POMO_FOCUS, 33);
    eb_pomo_set_sound(&a.pomo, EB_SND_PLIP);
    a.pomo.sound_repeat = 1; a.pomo.show_numbers = 0; a.pomo.feature = 0; a.pomo.on = 0;
    a.pomo.presets[1].focus_min = 77;
    eb_app_init(&app, 0, 1);
    n = (int)eb_settings_format(&app, &a, buf, sizeof buf);
    CHECK(n > 0 && strstr(buf, "pomo_focus=33") && strstr(buf, "pomo_p2_focus=77"));
    eb_prefs_default(&b);
    eb_settings_parse(buf, (size_t)n, &app, &b);
    CHECK(eb_pomo_field(&b.pomo, EB_POMO_FOCUS) == 33 && b.pomo.sound == EB_SND_PLIP && b.pomo.sound_repeat && !b.pomo.show_numbers &&
          !b.pomo.feature && !b.pomo.on && b.pomo.presets[1].focus_min == 77 && !b.pomo.cy.running);
    {
        static const char bad[] = "pomo_focus=nan\npomo_sessions=99999999999\npomo_sound=-5\npomo_p1_short=1e300\npomo_unknown=3\npomo_=1\n";
        eb_prefs_default(&b);
        eb_settings_parse(bad, sizeof bad - 1, &app, &b);
        CHECK(eb_pomo_field(&b.pomo, EB_POMO_FOCUS) >= EB_CY_FOCUS_MIN && eb_pomo_field(&b.pomo, EB_POMO_SESSIONS) == EB_CY_SESS_MAX && b.pomo.sound == 0);
    }
}

int main(void)
{
    test_sequence();
    test_manual_mode();
    test_auto_mode();
    test_pause_reset_skip();
    test_clamp_and_apply();
    test_sound();
    test_pomo_state();
    printf("%d checks, %d failures\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
