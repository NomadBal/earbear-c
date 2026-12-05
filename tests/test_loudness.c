/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Measures every preset at the same volume: flat rms and A-weighted level of the settled sound (dB re full scale), and for the
 * pair Fireplace -> Rain the A-weighted level block by block during a switch. Usage: loudness_dump [vol] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/app.h"

#include "aweight.h"
#define W 2048
static float out[EB_HOP * 2];
static const char *NAMES[] = {"Brown", "Pink", "White", "Grey", "Infra", "Ultra", "Voice mask", "Sea", "Rain", "Train", "Airplane", "Fireplace", "Heartbeat", "Storm"};

static double flat(const float *o)
{
    double s = 0; int i;
    for (i = 0; i < EB_HOP; i++) s += (double)o[2 * i] * o[2 * i];
    return 10 * log10(s / EB_HOP + 1e-20);
}

static double now;
static void run(eb_app *a, eb_engine *e, double *al, double *fl)
{
    eb_engine_params p;
    memset(&p, 0, sizeof p);
    eb_app_engine_params(a, now, &p);
    eb_engine_step(e, &p, out);
    now += (double)EB_HOP / 44100.0;
    eb_app_tick(a, now, (double)EB_HOP / 44100.0);
    *al = a_level_block(out); *fl = flat(out);
}

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static double settled(const char *name, double vol, int loud, double *flat_db)
{
    eb_app a; eb_engine *e = eb_engine_new(44100, 5);
    double al = 0, fl = 0, sa = 0, sf = 0;
    int b;
    now = 100; eb_app_init(&a, now, 1); a.vol = vol; a.loud_on = loud;
    eb_app_use_preset(&a, name, now); eb_app_set_play(&a, 1);
    for (b = 0; b < 300; b++) { run(&a, e, &al, &fl); if (b >= 200) { sa += al; sf += fl; } }
    eb_engine_free(e);
    *flat_db = sf / 100;
    return sa / 100;
}

/* With the rule on, the sounds the ear hears much louder or quieter than the rms says are brought closer; the flat rms stays within the safety
 * window (never more than +2 dB over the old level, which is what keeps low-frequency drive in check). */
int main(int argc, char **argv)
{
    double vol = argc > 1 ? atof(argv[1]) : 0.35, f0, f1, ar0, ar1, af0, af1;
    int i;
    for (i = 0; i < 14; i++) {
        double a_off = settled(NAMES[i], vol, 0, &f0), a_on = settled(NAMES[i], vol, 1, &f1);
        printf("%-11s off: flat %6.1f A %6.1f   on: flat %6.1f A %6.1f\n", NAMES[i], f0, a_off, f1, a_on);
        CHECK(f1 - f0 < 2.2, "%s: boost %.1f dB over the flat trim", NAMES[i], f1 - f0);
        CHECK(f1 - f0 > -9.2, "%s: cut %.1f dB", NAMES[i], f1 - f0);
    }
    ar0 = settled("Rain", vol, 0, &f0); af0 = settled("Fireplace", vol, 0, &f0);
    ar1 = settled("Rain", vol, 1, &f1); af1 = settled("Fireplace", vol, 1, &f1);
    printf("Rain minus Fireplace, A-weighted: off %.1f dB, on %.1f dB\n", ar0 - af0, ar1 - af1);
    CHECK(ar0 - af0 > 8.0, "rule off keeps the Python behaviour: gap %.1f", ar0 - af0);
    CHECK(ar1 - af1 < 5.0 && ar1 - af1 > 0.0, "rule on: Rain no more than 5 dB above Fireplace, gap %.1f", ar1 - af1);
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
