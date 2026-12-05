/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Goes from presets to presets through the real app rules and the real engine, like clicking the chips while playing, and measures the
 * loudness the ear hears (A-weighted, over 4 blocks = 0.19 s) all along the switch. The rule: nothing during the change may be louder
 * than the louder of the two sounds it goes between, by more than 2.5 dB. This is the "no trauma" test (Fireplace -> Rain, ...). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/app.h"
#include "aweight.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char *NAMES[] = {"Brown", "Pink", "White", "Grey", "Infra", "Ultra", "Voice mask", "Sea", "Rain", "Train", "Airplane",
                              "Fireplace", "Heartbeat", "Storm"};
#define NN 14
#define SETTLE 220
#define MOVE 220

static double now;
static float out[EB_HOP * 2];

static double step(eb_app *a, eb_engine *e)
{
    eb_engine_params p;
    memset(&p, 0, sizeof p);
    eb_app_engine_params(a, now, &p);
    eb_engine_step(e, &p, out);
    now += (double)EB_HOP / 44100.0;
    eb_app_tick(a, now, (double)EB_HOP / 44100.0);
    return a_level_block(out);
}

static double power_mean(const double *v, int n)       /* mean level in dB of n block levels, averaged as power */
{
    double s = 0;
    int i;
    for (i = 0; i < n; i++) s += pow(10, v[i] / 10);
    return 10 * log10(s / n);
}

/* settled level of a preset reached from itself, 4-block power average, maximum over the window */
static double settled(const char *name, int loud)
{
    eb_app a;
    eb_engine *e = eb_engine_new(44100, 21);
    double l[SETTLE], best = -1e9;
    int b;
    now = 100.0;
    eb_app_init(&a, now, 1);
    a.loud_on = loud;
    eb_app_use_preset(&a, name, now);
    eb_app_set_play(&a, 1);
    for (b = 0; b < SETTLE; b++) l[b] = step(&a, e);
    for (b = 80; b + 4 <= SETTLE; b++) best = fmax(best, power_mean(l + b, 4));
    eb_engine_free(e);
    return best;
}

int main(int argc, char **argv)
{
    int from, to, b, loud, step_from = argc > 1 ? atoi(argv[1]) : 2;
    double worst = -99;
    const char *wf = "", *wt = "";
    for (loud = 0; loud < 2; loud++) {
        double lev[NN];
        for (from = 0; from < NN; from++) lev[from] = settled(NAMES[from], loud);
        if (!loud)
            continue;                           /* the rule off is only there to be compared in test_loudness */
        for (from = 0; from < NN; from += step_from) {
            if (step_from > 1 && from == 10) from = 11;           /* make sure Fireplace (11) is in the sample */
            for (to = 0; to < NN; to++) {
                eb_app a;
                eb_engine *e = eb_engine_new(44100, 11);
                double l[MOVE], peak = -1e9, excess, ref;
                if (from == to) continue;
                now = 100.0;
                eb_app_init(&a, now, 1);
                a.loud_on = loud;
                eb_app_use_preset(&a, NAMES[from], now);
                eb_app_set_play(&a, 1);
                for (b = 0; b < SETTLE; b++) step(&a, e);
                eb_app_use_preset(&a, NAMES[to], now);
                for (b = 0; b < MOVE; b++) l[b] = step(&a, e);
                for (b = 0; b + 4 <= MOVE; b++) peak = fmax(peak, power_mean(l + b, 4));
                ref = fmax(lev[from], lev[to]);
                excess = peak - ref;
                if (excess > worst) { worst = excess; wf = NAMES[from]; wt = NAMES[to]; }
                if (!strcmp(NAMES[from], "Fireplace") && !strcmp(NAMES[to], "Rain"))
                    printf("Fireplace -> Rain: loudest moment %.1f dB, Fireplace %.1f dB, Rain %.1f dB\n", peak, lev[from], lev[to]);
                CHECK(excess < 2.5, "%s -> %s: loudest moment %.1f dB vs louder end %.1f dB (+%.1f)", NAMES[from], NAMES[to], peak, ref, excess);
                eb_engine_free(e);
            }
        }
    }
    printf("worst excess over the louder end: %+.1f dB (%s -> %s)\n%d checks, %d failures\n", worst, wf, wt, checks, fails);
    return fails ? 1 : 0;
}
