/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sound.c - see sound.h. Each note is a sine (plus a little 2nd harmonic) with a 5 ms attack, an exponential
 * decay and a short linear release, so there are no clicks. Optional pitch glide gives the "plip" its water-drop feel. */
#include "pomo_sound.h"

#include <math.h>
#include <string.h>

typedef struct {
    double start, dur; /* seconds */
    double f0, f1;     /* start and end frequency (Hz); the glide takes "glide" seconds */
    double glide;
    double amp;
    double tau;        /* decay time constant (s) */
    double h2;         /* level of the 2nd harmonic */
} Note;

static const Note DING[] = {
    {0.00, 0.14, 1046.5, 1046.5, 0.0, 0.30, 0.05, 0.20}, /* C6 */
    {0.16, 0.14, 1318.5, 1318.5, 0.0, 0.30, 0.05, 0.20}, /* E6 */
    {0.32, 0.14, 1568.0, 1568.0, 0.0, 0.30, 0.05, 0.20}, /* G6 */
    {0.50, 1.20, 2093.0, 2093.0, 0.0, 0.34, 0.35, 0.25}, /* C7, the ring */
};
#define DING_SECONDS 2.7 /* notes end at 1.7 s, the rest is silence */

/* Plip is a low, warm fireplace: a faint rumbling bed, a few soft crackles and four low wooden taps
 * (A3, E3, A3, E3: an open fifth, no third). Only deep notes and low-passed noise, nothing above about 1.5 kHz.
 * The noise is a fixed pseudo-random sequence, so the sound is identical on every run. */
static const Note PLIP_TAPS[] = {
    {0.20, 0.55, 220.0, 220.0, 0.0, 0.20, 0.14, 0.20},
    {0.80, 0.55, 164.8, 164.8, 0.0, 0.22, 0.16, 0.20},
    {1.40, 0.55, 220.0, 220.0, 0.0, 0.20, 0.14, 0.20},
    {2.00, 0.55, 164.8, 164.8, 0.0, 0.22, 0.16, 0.20},
};
#define PLIP_SECONDS 3.6 /* the fire fades out by 3.0 s, the rest is silence */
#define FIRE_ACTIVE 3.0

static float s_mix[EB_SND_MAX_SAMPLES];

static uint32_t s_rng = 2463534242u;

static double rnd(void) /* 0 <= x < 1 */
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return (double)(s_rng >> 8) / 16777216.0;
}

static void add_note(const Note *n, size_t total)
{
    const double two_pi = 6.28318530717958647692;
    size_t first = (size_t)(n->start * EB_SND_RATE), count = (size_t)(n->dur * EB_SND_RATE), i;
    double phase = 0.0;

    for (i = 0; i < count && first + i < total; i++) {
        double t = (double)i / EB_SND_RATE;
        double f = n->glide > 0.0 && t < n->glide ? n->f0 + (n->f1 - n->f0) * (t / n->glide) : n->f1;
        double att = t < 0.005 ? t / 0.005 : 1.0;
        double rel = n->dur - t < 0.008 ? (n->dur - t) / 0.008 : 1.0;
        double env;

        if (n->tau > 0.0) {
            env = n->amp * att * rel * exp(-t / n->tau);
        } else { /* smooth swell */
            double sw = sin(3.14159265358979323846 * t / n->dur);
            env = n->amp * sw * sw;
        }

        phase += two_pi * f / EB_SND_RATE;
        s_mix[first + i] += (float)(env * (sin(phase) + n->h2 * sin(2.0 * phase)));
    }
}

static void add_fire(size_t total)
{
    const double pi = 3.14159265358979323846;
    double lp1 = 0.0, lp2 = 0.0;
    size_t i, k;

    s_rng = 2463534242u; /* same sequence every time */
    /* bed: brown-ish rumble (two one-pole low-passes, about 350 Hz) with a slow swell in and out */
    for (i = 0; i < total; i++) {
        double t = (double)i / EB_SND_RATE, sw, w = rnd() * 2.0 - 1.0;

        lp1 += 0.10 * (w - lp1);
        lp2 += 0.10 * (lp1 - lp2);
        if (t < FIRE_ACTIVE) {
            sw = sin(pi * t / FIRE_ACTIVE);
            s_mix[i] += (float)(0.55 * lp2 * sw * sw);
        }
    }
    /* crackles: short low-passed noise pops, soft and sparse */
    for (k = 0; k < 14; k++) {
        double start = 0.12 + rnd() * 2.4, dur = 0.008 + rnd() * 0.022, amp = 0.025 + rnd() * 0.06, lp = 0.0;
        size_t first = (size_t)(start * EB_SND_RATE), count = (size_t)(dur * EB_SND_RATE * 4.0);

        for (i = 0; i < count && first + i < total; i++) {
            double t = (double)i / EB_SND_RATE, att = t < 0.001 ? t / 0.001 : 1.0;
            lp += 0.30 * ((rnd() * 2.0 - 1.0) - lp);
            s_mix[first + i] += (float)(amp * att * exp(-t / (dur / 2.5)) * lp * 2.0);
        }
    }
    /* a soft thump at the start of every tap makes it slightly percussive */
    for (k = 0; k < sizeof PLIP_TAPS / sizeof PLIP_TAPS[0]; k++) {
        size_t first = (size_t)(PLIP_TAPS[k].start * EB_SND_RATE), count = (size_t)(0.012 * EB_SND_RATE);
        double l = 0.0;

        for (i = 0; i < count && first + i < total; i++) {
            double t = (double)i / EB_SND_RATE;
            l += 0.2 * ((rnd() * 2.0 - 1.0) - l);
            s_mix[first + i] += (float)(0.10 * exp(-t / 0.004) * l);
        }
    }
}

size_t eb_pomo_sound_render(int kind, int16_t *out, size_t max_samples)
{
    const Note *notes;
    size_t nnotes, total, i;

    if (kind == EB_SND_DING) {
        notes = DING;
        nnotes = sizeof DING / sizeof DING[0];
        total = (size_t)(DING_SECONDS * EB_SND_RATE);
    } else if (kind == EB_SND_PLIP) {
        notes = PLIP_TAPS;
        nnotes = sizeof PLIP_TAPS / sizeof PLIP_TAPS[0];
        total = (size_t)(PLIP_SECONDS * EB_SND_RATE);
    } else {
        return 0;
    }
    if (total > EB_SND_MAX_SAMPLES || total > max_samples)
        return 0;
    memset(s_mix, 0, total * sizeof s_mix[0]);
    for (i = 0; i < nnotes; i++)
        add_note(&notes[i], total);
    if (kind == EB_SND_PLIP)
        add_fire(total);
    for (i = 0; i < total; i++) {
        double v = s_mix[i];
        if (v > EB_SND_PEAK)
            v = EB_SND_PEAK; /* hard safety cap, normally never reached */
        if (v < -EB_SND_PEAK)
            v = -EB_SND_PEAK;
        out[i] = (int16_t)lrint(v * 32767.0);
    }
    return total;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

size_t eb_pomo_sound_wav(int kind, uint8_t *buf, size_t buf_size)
{
    static int16_t pcm[EB_SND_MAX_SAMPLES];
    size_t n, i, bytes;

    n = eb_pomo_sound_render(kind, pcm, EB_SND_MAX_SAMPLES);
    if (n == 0)
        return 0;
    bytes = n * 2;
    if (buf_size < 44 + bytes)
        return 0;
    memcpy(buf, "RIFF", 4);
    put32(buf + 4, (uint32_t)(36 + bytes));
    memcpy(buf + 8, "WAVEfmt ", 8);
    put32(buf + 16, 16);
    put16(buf + 20, 1); /* PCM */
    put16(buf + 22, 1); /* mono */
    put32(buf + 24, EB_SND_RATE);
    put32(buf + 28, EB_SND_RATE * 2);
    put16(buf + 32, 2);
    put16(buf + 34, 16);
    memcpy(buf + 36, "data", 4);
    put32(buf + 40, (uint32_t)bytes);
    for (i = 0; i < n; i++)
        put16(buf + 44 + 2 * i, (uint16_t)pcm[i]);
    return 44 + bytes;
}
