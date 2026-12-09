/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests of src/app.c. Reads 'text<TAB>minutes' lines from the file given as argv[1] (made by tests/parse_cases.py from the
 * Python parse_minutes, 'None' = not understood) and compares; then checks a few rules of the program state. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/app.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char **argv)
{
    char line[256];
    eb_app a;
    int i;
    if (argc > 1) {
        FILE *f = fopen(argv[1], "r");
        if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
        while (fgets(line, sizeof line, f)) {
            char *tab = strchr(line, '\t'), *nl = strchr(line, '\n');
            int want, got;
            if (!tab) continue;
            if (nl) *nl = 0;
            *tab = 0;
            want = strcmp(tab + 1, "None") ? atoi(tab + 1) : -1;
            got = eb_parse_minutes(line);
            CHECK(got == want, "parse_minutes(\"%s\"): C %d, Python %d", line, got, want);
        }
        fclose(f);
    }
    eb_app_init(&a, 100.0, 1);
    CHECK(a.vol == 0.35 && a.sleep_minutes == 60 && a.timer_end < 0, "defaults");
    CHECK(eb_app_use_preset(&a, "Pink", 100) == 0 && a.db[3] == -9 && !a.gl_on, "while stopped a preset arrives at once");
    eb_app_reset(&a, 100);
    eb_app_set_play(&a, 1);
    CHECK(eb_app_use_preset(&a, "Pink", 100) == 0 && !strcmp(a.cur, "Pink"), "preset Pink");
    CHECK(a.db[3] == -30 && eb_app_goal(&a)[3] == -9, "the bands do not jump: db %g goal %g", a.db[3], eb_app_goal(&a)[3]);
    eb_app_tick(&a, 101.0, 0.06);
    CHECK(a.db[3] < -9 && a.db[3] > -30, "half way after 1 s: %g", a.db[3]);
    eb_app_tick(&a, 103.0, 0.06);
    CHECK(a.db[3] == -9 && !a.gl_on, "arrived after 2 s: %g", a.db[3]);
    /* duration: 2 s minimum, and never faster than 15 dB/s per band */
    eb_app_use_preset(&a, "Brown", 200);                 /* biggest change: 54 - 9... */
    CHECK(a.gl_dur >= 2.0 && a.gl_dur <= 4.0 + 1e-9, "duration %g", a.gl_dur);
    {
        double far = 0; int k;
        for (k = 0; k < 10; k++) far = fmax(far, fabs(a.goal[k] - a.gl_old[k]));
        CHECK(far / a.gl_dur <= EB_GLIDE_MAX_DBS + 1e-9, "speed %g dB/s", far / a.gl_dur);
    }
    eb_app_settle(&a);
    a.glide_on = 0;
    eb_app_use_preset(&a, "Pink", 300);
    CHECK(a.db[3] == -9 && !a.gl_on, "glide off: instant");
    a.glide_on = 1;
    CHECK(eb_app_use_preset(&a, "Nope", 100) == 1, "unknown preset");
    eb_app_use_preset(&a, "Train", 100);
    CHECK(a.rh.on && a.rh.pattern == EB_RH_TRAIN && a.rh.bpm == 46.0 && a.sw.on, "Train layers");
    eb_app_use_preset(&a, "Brown", 100);
    CHECK(!a.rh.on && !a.sw.on, "a plain preset clears layers");
    eb_app_settle(&a);
    eb_app_level(&a, -1, 5, 100);
    eb_app_settle(&a);
    CHECK(a.db[0] == -5 && a.db[9] == -59, "level down keeps shape: %g %g", a.db[0], a.db[9]);
    eb_app_level(&a, -1, 5, 100);
    eb_app_settle(&a);
    CHECK(a.db[9] == -60, "floor");
    eb_app_level(&a, 1, 5, 100);
    eb_app_settle(&a);
    CHECK(a.db[9] == -60 && a.db[0] == -5, "off band stays off when raising: %g", a.db[0]);
    eb_app_randomize(&a, 100);
    eb_app_settle(&a);
    for (i = 0; i < 10; i++) CHECK(a.db[i] >= -60 && a.db[i] <= 0, "random range");
    eb_app_sweep(&a, 100);
    CHECK(a.anim.on && a.anim.wave && !strcmp(a.cur, "Sweep"), "sweep");
    /* sleep timer */
    eb_app_set_play(&a, 1);
    eb_app_toggle_sleep(&a, 100);
    CHECK(a.timer_end == 100 + 3600, "timer end");
    eb_app_tick(&a, 100.1, 0.06);
    CHECK(a.timer_len > 3599 && a.timer_len < 3601, "timer len %g", a.timer_len);
    eb_app_add_sleep(&a, 30, 200);
    CHECK(a.sleep_minutes == 90 && a.timer_end == 100 + 3600 + 1800, "add 30");
    eb_app_add_sleep(&a, -9999, 200);
    CHECK(a.sleep_minutes == 1 && a.timer_end >= 260, "never below one minute");
    eb_app_reset_sleep(&a, 300);
    CHECK(a.sleep_minutes == 60 && a.timer_end == 3900, "reset");
    CHECK((eb_app_tick(&a, 4000, 0.06) & EB_EV_TIMER_ENDED) && !a.playing && a.timer_end < 0, "timer ends and stops playback");
    /* user presets */
    CHECK(eb_app_save_user(&a, "  Mine  ", 10) == 0 && a.n_user == 1 && !strcmp(a.user[0].name, "Mine"), "save user");
    CHECK(eb_app_save_user(&a, "Pink", 10) == 1, "built-in name refused");
    CHECK(eb_app_save_user(&a, "Random", 10) == 1, "Random refused");
    CHECK(eb_app_save_user(&a, "   ", 10) == 1, "empty refused");
    CHECK(eb_app_save_user(&a, "Mine", 10) == 0 && a.n_user == 1, "same name overwrites");
    for (i = 1; i < 10; i++) { char n[8]; snprintf(n, sizeof n, "p%d", i); CHECK(eb_app_save_user(&a, n, 10) == 0, "fill %d", i); }
    CHECK(eb_app_save_user(&a, "eleven", 10) == 2 && a.n_user == 10, "limit of 10");
    eb_app_delete_user(&a, "p3", 10);
    CHECK(a.n_user == 9, "delete");
    CHECK(eb_app_save_user(&a, "12345678901234567890", 10) == 0 && strlen(a.user[9].name) == 16, "name cut at 16");
    eb_app_use_preset(&a, "Mine", 10);
    CHECK(!strcmp(a.cur, "Mine"), "user preset recalled");
    /* panel actions: focus band, pitch drift, rotation, time cues */
    eb_app_init(&a, 0, 9);
    eb_app_set_focus(&a, 1000, 24, 0);
    eb_app_settle(&a);
    CHECK(a.db[5] == 0 && a.db[4] < -20 && a.db[4] > -30 && a.db[0] <= -59, "focus band shape: %g %g %g", a.db[0], a.db[4], a.db[5]);
    CHECK(!strcmp(a.cur, "Focus"), "focus is the highlighted name");
    eb_app_set_tape_mode(&a, 1, 0);
    eb_app_set_play(&a, 1);
    eb_app_tick(&a, 10.0, 10.0);
    CHECK(a.tape < -0.15 && a.tape >= -0.21, "slower pitch moves down 0.02 per second: %g", a.tape);
    eb_app_set_tape_mode(&a, 0, 10.0);
    CHECK(a.tape == 0.0, "reset pitch");
    eb_app_set_cycle_every(&a, 5, 0);
    CHECK(a.cycle_every == 60, "rotation never faster than 1 min");
    eb_app_set_cycle(&a, 1, 100.0);
    eb_app_use_preset(&a, "Pink", 100.0);
    a.cycle = 1; a.cycle_next = 160.0;
    eb_app_settle(&a);
    eb_app_tick(&a, 161.0, 0.06);
    CHECK(!strcmp(a.cur, "White") && a.cycle, "rotation moves to the next preset and goes on: '%s'", a.cur);
    eb_app_toggle_cue(&a);
    CHECK(a.cue_on, "cue on");
    eb_app_add_cue(&a, 30);
    CHECK(a.cue_every_min == 60, "cue +30");
    eb_app_add_cue(&a, -9999);
    CHECK(a.cue_every_min == 1, "cue never below 1");
    eb_app_reset_cue(&a);
    CHECK(a.cue_every_min == 30, "cue reset");
    /* found by the monkey test (tests/fuzz_monkey.c): hostile values must land on the quiet side, never overflow or overshoot */
    eb_app_init(&a, 0, 1);
    eb_app_set_band(&a, 3, NAN);
    CHECK(a.db[3] == -60.0, "a NaN band level means off");
    eb_app_set_vol(&a, NAN);
    CHECK(a.vol == 0.0, "a NaN volume means silent");
    eb_app_set_vol(&a, 1e300);
    CHECK(a.vol == 1.0, "volume is clamped");
    eb_app_add_sleep(&a, 2147483647, 0);
    CHECK(a.sleep_minutes == 720, "huge sleep step is clamped, no overflow");
    eb_app_add_cue(&a, 2147483647);
    CHECK(a.cue_every_min == 720, "huge cue step is clamped, no overflow");
    eb_app_use_preset(&a, "Rain", 100.0);
    (void)eb_app_tick(&a, 50.0, 0.05);                   /* the clock steps back during a glide */
    for (i = 0; i < EB_BANDS; i++)
        CHECK(a.db[i] >= -60.0 && a.db[i] <= 0.0, "band %d stays in range when the clock steps back (%g)", i, a.db[i]);
    eb_app_set_tape_mode(&a, 2, 0);
    (void)eb_app_tick(&a, 60.0, -INFINITY);
    CHECK(a.tape >= -1.0 && a.tape <= 1.0, "the tape drift survives a negative time step (%g)", a.tape);
    a.timer_end = 1e300;
    (void)eb_app_tick(&a, 10.0, 0.05);                   /* seconds to the end do not fit an int */
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
