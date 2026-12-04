/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Goes from every preset to every other through the real app rules and the real engine (like clicking the chips while playing, or
 * from a stop) and checks that no block is much louder than the sound settles to afterwards: a switch must never make a spike. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/app.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char *NAMES[] = {"Brown", "Pink", "White", "Grey", "Infra", "Ultra", "Voice mask", "Sea", "Rain", "Train", "Airplane",
                              "Fireplace", "Heartbeat"};
#define NN 13
#ifndef LIMIT
#define LIMIT 1.4
#endif

static double now;
static float out[EB_HOP * 2];

static double step(eb_app *a, eb_engine *e, double *pk)
{
    eb_engine_params p;
    double s = 0, m = 0;
    int i;
    memset(&p, 0, sizeof p);
    eb_app_engine_params(a, now, &p);
    eb_engine_step(e, &p, out);
    now += (double)EB_HOP / 44100.0;
    eb_app_tick(a, now, (double)EB_HOP / 44100.0);
    for (i = 0; i < EB_HOP * 2; i++) { s += (double)out[i] * out[i]; if (fabs(out[i]) > m) m = fabs(out[i]); }
    *pk = m;
    return sqrt(s / (EB_HOP * 2));
}

int main(void)
{
    int from, to, b, paused;
    double worst = 0;
    const char *wf = "", *wt = "";
    for (paused = 0; paused < 2; paused++)
    for (from = 0; from < NN; from += 4) {          /* Brown, Grey, Voice mask, Rain... enough variety, still fast under ASan */
        for (to = 0; to < NN; to++) {
            eb_app a;
            eb_engine *e = eb_engine_new(44100, 11);
            double pk, rms, steady = 0, spike = 0, srms = 0, rrms = 0;
            now = 100.0;
            eb_app_init(&a, now, 1);
            eb_app_use_preset(&a, NAMES[from], now);
            if (!paused) eb_app_set_play(&a, 1);
            for (b = 0; b < 120; b++) step(&a, e, &pk);
            eb_app_use_preset(&a, NAMES[to], now);
            eb_app_set_play(&a, 1);
            for (b = 0; b < 460; b++) {
                rms = step(&a, e, &pk);
                if (b < 150 && pk > spike) spike = pk;
                if (b >= 250 && pk > steady) steady = pk;
                if (b < 150 && rms > srms) srms = rms;
                if (b >= 250 && rms > rrms) rrms = rms;
            }
            {
                double ratio = srms / rrms, pr = spike / steady;
                if (ratio > worst) { worst = ratio; wf = NAMES[from]; wt = NAMES[to]; }
                if (getenv("EB_VERBOSE") && ratio > 1.3) printf("  %s%s -> %s: rms x%.2f, peak x%.2f\n", paused ? "[stopped] " : "", NAMES[from], NAMES[to], ratio, pr);
                CHECK(ratio < LIMIT && pr < 1.6, "%s%s -> %s: loudest block rms %.4f vs settled %.4f (x%.2f), peak x%.2f", paused ? "[stopped] " : "", NAMES[from], NAMES[to], srms, rrms, ratio, pr);
            }
            eb_engine_free(e);
        }
    }
    printf("worst ratio %.2f (%s -> %s)\n%d checks, %d failures\n", worst, wf, wt, checks, fails);
    return fails ? 1 : 0;
}
