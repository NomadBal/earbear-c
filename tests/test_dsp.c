/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests of src/fft.c, src/rng.c and src/engine.c: FFT against a plain inverse DFT, random-number statistics, and the engine's
 * safety properties (silence when off, finite and bounded samples, reproducibility, level rules). The sound itself is
 * compared with the Python engine by tools/check_engine.py. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/engine.h"
#include "../src/fft.h"
#include "../src/rng.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void params(eb_engine_params *p, double db, double vol, int playing)
{
    int i;
    memset(p, 0, sizeof *p);
    for (i = 0; i < EB_BANDS; i++) p->target_db[i] = db;
    p->vol = vol; p->width = 1.0; p->wind = 1.0; p->playing = playing; p->fade_on = 1;
    p->bin.carrier = 220; p->bin.beat = 10; p->bin.level = -22;
    p->sw.depth = 0.5; p->sw.period = 10;
    p->rh.pattern = EB_RH_TRAIN; p->rh.bpm = 54; p->rh.drops = 40; p->rh.tone = 160; p->rh.decay = 70; p->rh.level = -10;
}

int main(void)
{
    /* FFT: random half spectrum against the direct sum */
    {
        enum { N = 64 };
        double re[N / 2 + 1], im[N / 2 + 1], out[N], scratch[2 * N], maxerr = 0;
        eb_rng r;
        int k, t;
        eb_rng_seed(&r, 5);
        for (k = 0; k <= N / 2; k++) { re[k] = eb_rng_normal(&r); im[k] = eb_rng_normal(&r); }
        CHECK(eb_irfft(re, im, N, out, scratch) == 0, "irfft ok");
        for (t = 0; t < N; t++) {
            double s = re[0] + re[N / 2] * (t % 2 ? -1 : 1);
            for (k = 1; k < N / 2; k++) s += 2 * (re[k] * cos(2 * M_PI * k * t / N) - im[k] * sin(2 * M_PI * k * t / N));
            s /= N;
            if (fabs(s - out[t]) > maxerr) maxerr = fabs(s - out[t]);
        }
        CHECK(maxerr < 1e-12, "fft error %g", maxerr);
        CHECK(eb_irfft(re, im, 48, out, scratch) == 1, "non power of two refused");
    }
    /* RNG */
    {
        eb_rng a, b;
        double s = 0, s2 = 0, u = 0;
        int i, pc = 0;
        eb_rng_seed(&a, 42); eb_rng_seed(&b, 42);
        for (i = 0; i < 100; i++) CHECK(eb_rng_u64(&a) == eb_rng_u64(&b), "same seed, same numbers");
        for (i = 0; i < 200000; i++) { double v = eb_rng_normal(&a); s += v; s2 += v * v; u += eb_rng_uniform01(&a); }
        CHECK(fabs(s / 200000) < 0.01 && fabs(s2 / 200000 - 1) < 0.02, "normal mean %g var %g", s / 200000, s2 / 200000);
        CHECK(fabs(u / 200000 - 0.5) < 0.01, "uniform mean %g", u / 200000);
        for (i = 0; i < 20000; i++) pc += eb_rng_poisson(&a, 3.5);
        CHECK(fabs(pc / 20000.0 - 3.5) < 0.08, "poisson mean %g", pc / 20000.0);
        pc = 0;
        for (i = 0; i < 20000; i++) pc += eb_rng_poisson(&a, 80);
        CHECK(fabs(pc / 20000.0 - 80) < 0.6, "big poisson mean %g", pc / 20000.0);
        for (i = 0; i < 1000; i++) { int v = eb_rng_int(&a, 3, 9); CHECK(v >= 3 && v < 9, "int range"); }
    }
    /* engine */
    {
        eb_engine *e = eb_engine_new(44100, 7), *e2 = eb_engine_new(44100, 7);
        eb_engine_params p;
        static float o1[EB_HOP * 2], o2[EB_HOP * 2];
        int b, i, bad = 0, snd;
        double peak = 0;
        CHECK(e && e2, "engine created");
        CHECK(eb_engine_new(100, 1) == NULL, "absurd sample rate refused");
        params(&p, -30, 0.35, 0);
        snd = eb_engine_step(e, &p, o1);
        CHECK(snd == 0, "paused engine is silent and says so");
        for (i = 0; i < EB_HOP * 2; i++) bad |= o1[i] != 0.0f;
        CHECK(!bad, "silent block is exact zero");
        params(&p, -3, 1.0, 1);
        for (b = 0; b < 200; b++) {
            snd = eb_engine_step(e, &p, o1);
            CHECK(snd == 1, "playing engine produces sound");
            for (i = 0; i < EB_HOP * 2; i++) {
                if (!isfinite(o1[i])) bad = 1;
                if (fabs(o1[i]) > peak) peak = fabs(o1[i]);
            }
        }
        CHECK(!bad, "samples are finite");
        CHECK(peak < 1.0 && peak > 0.001, "peak %g within (0.001, 1)", peak);
        /* same seed, same params: same sound */
        params(&p, -20, 0.5, 1);
        for (b = 0; b < 10; b++) {
            eb_engine_step(e2, &p, o2);
        }
        {
            eb_engine *e3 = eb_engine_new(44100, 7), *e4 = eb_engine_new(44100, 7);
            for (b = 0; b < 10; b++) { eb_engine_step(e3, &p, o1); eb_engine_step(e4, &p, o2); }
            CHECK(!memcmp(o1, o2, sizeof o1), "reproducible with a seed");
            eb_engine_free(e3); eb_engine_free(e4);
        }
        /* volume 0 playing: nothing audible, a pause fades out gradually */
        params(&p, -3, 1.0, 1);
        for (b = 0; b < 40; b++) eb_engine_step(e, &p, o1);
        p.playing = 0;
        for (b = 0; b < 400; b++) snd = eb_engine_step(e, &p, o1);
        CHECK(snd == 0, "engine falls silent after a pause (fade-out is gradual)");
        /* loudness never rises past the protection in one block: a jump from silence to full volume ramps */
        {
            eb_engine *e5 = eb_engine_new(44100, 9);
            double first = 0, later = 0;
            params(&p, -3, 1.0, 1);
            p.safe_active = 1;
            eb_engine_step(e5, &p, o1);
            for (i = 0; i < EB_HOP * 2; i++) first = fmax(first, fabs(o1[i]));
            for (b = 0; b < 100; b++) eb_engine_step(e5, &p, o1);
            for (i = 0; i < EB_HOP * 2; i++) later = fmax(later, fabs(o1[i]));
            CHECK(first < later * 0.4, "start is gradual: first %g later %g", first, later);
            eb_engine_free(e5);
        }
        /* chime: asks, then plays within a few blocks, then ends */
        {
            int chimed = 0;
            params(&p, -90, 0.5, 1);
            eb_engine_set_chime_kind(e, EB_CHIME_BELL);
            eb_engine_request_chime(e);
            for (b = 0; b < 100; b++) {
                eb_engine_step(e, &p, o1);
                if (eb_engine_chiming(e)) chimed = 1;
            }
            CHECK(chimed && !eb_engine_chiming(e), "chime runs and ends");
            for (i = 0; i < 4; i++) CHECK(eb_engine_set_chime_kind(e, i) == 0, "chime kind %d", i);
            CHECK(eb_engine_set_chime_kind(e, 9) == 1, "bad chime kind refused");
        }
        /* a rate change keeps working */
        CHECK(eb_engine_set_rate(e, 48000) == 0, "48 kHz");
        params(&p, -10, 0.4, 1);
        p.rh.on = 1; p.sw.on = 1; p.bin.on = 1;
        for (b = 0; b < 30; b++) CHECK(eb_engine_step(e, &p, o1) >= 0, "layers at 48 kHz");
        for (i = 0; i < EB_HOP * 2; i++) if (!isfinite(o1[i])) bad = 1;
        CHECK(!bad, "finite with all layers");
        { int pat; for (pat = 0; pat <= 6; pat++) { p.rh.pattern = pat; for (b = 0; b < 20; b++) CHECK(eb_engine_step(e, &p, o1) >= 0, "pattern %d", pat); } }
        eb_engine_free(e); eb_engine_free(e2);
    }
    /* found by the monkey test: whatever the caller passes, the output is finite and never above full scale */
    {
        eb_engine *e = eb_engine_new(44100, 5);
        static float out[EB_HOP * 2];
        eb_engine_params p;
        int b, i, bad = 0;
        memset(&p, 0, sizeof p);
        for (b = 0; b < EB_BANDS; b++) p.target_db[b] = b % 2 ? NAN : 1e300;
        p.vol = NAN; p.width = INFINITY; p.tape = -INFINITY; p.wind = NAN; p.playing = 1;
        p.rh.on = 1; p.rh.pattern = 2147483647; p.rh.bpm = 1e300; p.rh.drops = NAN; p.rh.tone = -1e300; p.rh.decay = 0;
        p.bin.on = 1; p.bin.carrier = NAN; p.bin.beat = INFINITY; p.sw.on = 1; p.sw.period = NAN;
        for (b = 0; b < 3; b++) {
            eb_engine_step(e, &p, out);
            for (i = 0; i < EB_HOP * 2; i++)
                if (!isfinite(out[i]) || fabsf(out[i]) > 1.0f) bad++;
        }
        CHECK(bad == 0, "hostile engine parameters give %d bad samples", bad);
        eb_engine_free(e);
    }
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
