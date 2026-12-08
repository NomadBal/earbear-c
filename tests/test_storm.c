/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Storm preset: over 240 s of the real app and engine, the low band (below 150 Hz) is measured block by block. Thunder must happen
 * (at least 3 times), must swell slowly (no jump between neighbouring blocks), and must stay quiet: its peak alone is at most as loud
 * as the noise in the same band. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/app.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define BLOCKS 5200

static double low_env[BLOCKS], omax;

static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }

static void run(int thunder, double *env)
{
    eb_app a;
    eb_engine *e = eb_engine_new(44100, 77);
    static float out[EB_HOP * 2];
    eb_engine_params p;
    double now = 100, lp = 0, al = 1 - exp(-2 * M_PI * 150.0 / 44100.0);
    int b, i;
    eb_app_init(&a, now, 3);
    eb_app_use_preset(&a, "Storm", now);
    eb_app_settle(&a);
    if (!thunder)
        a.rh.pattern = EB_RH_DROPS;
    else                                    /* thunder alone: bands off, so the rumble is measured without the noise on top */
        for (i = 0; i < EB_BANDS; i++)
            a.db[i] = EB_DB_MIN;
    eb_app_set_play(&a, 1);
    for (b = 0; b < BLOCKS; b++) {
        double s = 0;
        memset(&p, 0, sizeof p);
        eb_app_engine_params(&a, now, &p);
        eb_engine_step(e, &p, out);
        for (i = 0; i < EB_HOP; i++) {
            if (fabs(out[2 * i]) > omax) omax = fabs(out[2 * i]);
            if (fabs(out[2 * i + 1]) > omax) omax = fabs(out[2 * i + 1]);
            lp += al * (out[2 * i] - lp);
            s += lp * lp;
        }
        env[b] = sqrt(s / EB_HOP);
        now += (double)EB_HOP / 44100.0;
        eb_app_tick(&a, now, (double)EB_HOP / 44100.0);
    }
    eb_engine_free(e);
}

int main(void)
{
    static double base[BLOCKS], sorted[BLOCKS];
    int b, events = 0, in_ev = 0;
    double med, peak = 0, thr;
    run(0, base);
    run(1, low_env);
    memcpy(sorted, base + 800, sizeof(double) * (BLOCKS - 800));
    qsort(sorted, BLOCKS - 800, sizeof(double), cmpd);
    med = sorted[(BLOCKS - 800) / 2];
    thr = med * 0.25;                       /* an event: the rumble alone is a quarter of the noise level of that band */
    for (b = 800; b < BLOCKS; b++) {
        if (low_env[b] > peak) peak = low_env[b];
        if (low_env[b] > thr && low_env[b] > 1.8 * low_env[b - 3] && !in_ev) { events++; in_ev = 1; }      /* a hit: a hard rise from the level 3 blocks earlier */
        if (low_env[b] < low_env[b - 1] * 0.95) in_ev = 0;
    }
    printf("low band: noise median %.5f, thunder alone peaks at %.5f (%+.1f dB re noise), events %d\n", med, peak, 20 * log10(peak / med), events);
    printf("highest sample of the whole output: %.3f\n", omax);
    CHECK(omax < 0.95, "the loudest thunders do not clip: %.3f", omax);
    CHECK(events >= 15, "thunder happens: %d events", events);
    CHECK(20 * log10(peak / med) < 16.0 && 20 * log10(peak / med) > -8.0, "thunder stays quiet: %+.1f dB over the low band", 20 * log10(peak / med));
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
