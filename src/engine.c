/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Port of class Engine of earbear.py. See engine.h. Block size EB_HOP, window EB_N. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "fft.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define H EB_HOP
#define N EB_N
#define NB (EB_N / 2 + 1)
#define RMS_MAX 0.115
#define SAFE_RMS 2.5
#define WARN 0.75
#define MAX_EVENTS 512
#define BIN_GAIN 4.0                /* binaural level: the Python engine uses 2.0; NomadBal found it too low twice (b6, b7): +6 dB in all */

static const double BAND_HZ[EB_BANDS] = {32, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
static double LF[EB_BANDS];
static int lf_ready;

typedef struct { int ht; double a, p; } event;

#define TH_VARIANTS 5               /* distinct pre-rendered thunders, so no two in a row are alike */
struct eb_engine {
    int fs;
    eb_rng rng;
    double tail[2][H];
    double cur[EB_BANDS], mcur, dcur, safe_g, trim, tcur;
    double swd, swph, swj, bcur, phl, phr;
    double lf[NB], shape[NB], win[N], ref, norm, awt[NB], ref_a;
    int maxn;
    double *rbuf[2];
    event ev[MAX_EVENTS];
    int nev, rk, rkey_cyc, rkey_pat;
    long long rpos;
    double *waves[4]; int wn[4];
    double *thumps[2]; int tn[2];
    double *cwaves[6]; int cn[6];
    int waves_ready;
    double wkey_tone, wkey_decay; int wkey_fs;
    double *cue_wave; int cue_n, cue_kind, cue_req, cue_pos, cue_wait;
    double re[NB], im[NB], mid[N], side[N], fftbuf[2 * N], gbuf[NB];
    double blk[2][H];
    float *th_wave[TH_VARIANTS]; int th_n, th_pos[4], th_var[4], th_wait;       /* distant thunder: pre-rendered rumble, position (-1 = none), blocks to the next one */
    double th_pan[4], th_gain[4];
};

double eb_low_boost(double f)
{
    double f2 = f * f, frac = 0.3, cap = 8.0, ra, a;
    ra = pow(12194.0, 2) * f2 * f2 / ((f2 + 20.6 * 20.6) * sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + pow(12194.0, 2)));
    a = 20 * log10(ra > 1e-12 ? ra : 1e-12) + 2.0;
    return pow(10.0, eb_clamp(-frac * a, 0.0, cap) / 20);
}

static void dbv(const double *in, double *out)
{
    int i;
    for (i = 0; i < EB_BANDS; i++)
        out[i] = in[i] <= EB_DB_MIN ? EB_DB_OFF : in[i];
}

/* np.interp with constant extrapolation */
static double interp(double x, const double *xp, const double *fp, int n)
{
    int j;
    if (x <= xp[0])
        return fp[0];
    if (x >= xp[n - 1])
        return fp[n - 1];
    for (j = 0; j < n - 2 && x >= xp[j + 1]; j++)
        ;
    return (fp[j + 1] - fp[j]) / (xp[j + 1] - xp[j]) * (x - xp[j]) + fp[j];
}

static void amp(const eb_engine *e, const double *db, double tape, double *g)
{
    int k;
    for (k = 0; k < NB; k++)
        g[k] = pow(10.0, interp(e->lf[k] - tape, LF, db, EB_BANDS) / 20) * e->shape[k];
}

static double power(eb_engine *e, const double *db, double tape)
{
    double s = 0.0;
    int k;
    amp(e, db, tape, e->gbuf);
    for (k = 0; k < NB; k++)
        s += e->gbuf[k] * e->gbuf[k];
    return s;
}

/* A-weighting as a power gain at frequency f (1 at 1 kHz) */
static double a_weight(double f)
{
    double f2 = f * f, ra = pow(12194.0, 2) * f2 * f2 / ((f2 + 20.6 * 20.6) * sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + pow(12194.0, 2)));
    return ra * ra * pow(10.0, 0.2);
}

static double power_a(eb_engine *e, const double *db)
{
    double s = 0.0;
    int k;
    amp(e, db, 0.0, e->gbuf);
    for (k = 0; k < NB; k++)
        s += e->gbuf[k] * e->gbuf[k] * e->awt[k];
    return s;
}

/* Loudness trim of a set of levels. Always the flat-power trim of the Python engine (constant rms). With `loud` set it is moved by the
 * difference of the A-weighted level to that of pink noise: presets that the ear hears louder than their rms (Rain, voices) come down by that
 * difference, up to 9 dB; presets it hears quieter (Fireplace, Sea, Brown) come up by 80% of it, at most 2 dB. The small boost limit is a safety
 * choice: low frequency energy is what drives speakers and headphones hardest, and a boost that the ear barely notices is not worth that. */
static double trim_of(eb_engine *e, const double *db, int loud)
{
    double p = fmax(power(e, db, 0.0), 1e-9), t = sqrt(e->ref / p);
    if (loud) {
        double pa = fmax(power_a(e, db), 1e-12), diff = 10.0 * log10(e->ref_a / pa) - 10.0 * log10(e->ref / p);
        t *= pow(10.0, (diff < 0 ? eb_clamp(diff, -9.0, 0.0) : eb_clamp(0.8 * diff, 0.0, 2.0)) / 20.0);
    }
    return fmin(10.0, t);
}

static void free_waves(eb_engine *e)
{
    int i;
    for (i = 0; i < 4; i++) { free(e->waves[i]); e->waves[i] = NULL; }
    for (i = 0; i < 2; i++) { free(e->thumps[i]); e->thumps[i] = NULL; }
    for (i = 0; i < 6; i++) { free(e->cwaves[i]); e->cwaves[i] = NULL; }
    { int q; for (q = 0; q < TH_VARIANTS; q++) { free(e->th_wave[q]); e->th_wave[q] = NULL; } }
    e->th_n = 0; e->th_pos[0] = e->th_pos[1] = e->th_pos[2] = e->th_pos[3] = -1; e->th_wait = -1;
    e->waves_ready = 0;
}

/* ---- chime ---- */
typedef struct { double r, a, dm; } part;

static void note(double *w, int n, int fs, double f, double t0, double dec, const part *parts, int np, double att)
{
    int i0 = (int)(t0 * fs), j, p;
    for (j = 0; j < n - i0; j++) {
        double t = (double)j / fs, tone = 0.0;
        for (p = 0; p < np; p++)
            tone += parts[p].a * sin(2 * M_PI * f * parts[p].r * t) * exp(-t / (dec * parts[p].dm));
        w[i0 + j] += (1 - exp(-t / att)) * exp(-t / dec) * tone;
    }
}

static int build_cue(eb_engine *e)
{
    int fs = e->fs, n = (int)(fs * 4.2), i, last = -1;
    double *w = (double *)calloc((size_t)n, sizeof(double)), mx = 0.0;
    if (!w)
        return 1;
    if (e->cue_kind == EB_CHIME_GLASS) {
        static const double fr[3] = {784.0, 1046.5, 1318.5};
        static const part p[3] = {{1, 1, 1}, {2.76, 0.25, 0.3}, {5.4, 0.08, 0.15}};
        for (i = 0; i < 3; i++)
            note(w, n, fs, fr[i], i * 0.2, 0.9, p, 3, 0.01);
    } else if (e->cue_kind == EB_CHIME_MARIMBA) {
        static const double fr[4] = {392.0, 493.9, 587.3, 784.0};
        static const part p[3] = {{1, 1, 1}, {4, 0.35, 0.25}, {10, 0.1, 0.1}};
        for (i = 0; i < 4; i++)
            note(w, n, fs, fr[i], i * 0.17, 0.28, p, 3, 0.003);
    } else if (e->cue_kind == EB_CHIME_BOWL) {
        static const part p1[3] = {{1, 1, 1}, {2.71, 0.3, 0.4}, {5.1, 0.1, 0.2}};
        static const part p2[1] = {{1, 0.8, 1}};
        note(w, n, fs, 432.0, 0.0, 1.5, p1, 3, 0.04);
        note(w, n, fs, 435.6, 0.0, 1.5, p2, 1, 0.04);
    } else {
        static const part p[3] = {{1, 1, 1}, {2, 0.3, 0.43}, {3, 0.1, 0.21}};
        note(w, n, fs, 392.0, 0.0, 0.7, p, 3, 0.02);
        note(w, n, fs, 523.25, 0.34, 0.7, p, 3, 0.02);
    }
    for (i = 0; i < n; i++)
        if (fabs(w[i]) > mx)
            mx = fabs(w[i]);
    if (mx < 1e-9)
        mx = 1e-9;
    for (i = 0; i < n; i++) {
        w[i] = w[i] / mx * 0.7;
        if (fabs(w[i]) > 0.002)
            last = i;
    }
    free(e->cue_wave);
    e->cue_wave = w;
    e->cue_n = last + 1;
    return 0;
}

static int setup(eb_engine *e, int fs)
{
    int k;
    double pink[EB_BANDS], pdb[EB_BANDS];
    if (fs < 8000 || fs > 384000)
        return 1;
    e->fs = fs;
    for (k = 0; k < NB; k++) {
        double f = (double)k * fs / N;
        f = f > 1.0 ? f : 1.0;
        e->lf[k] = log2(f);
        e->shape[k] = pow(eb_clamp(f / 20, 0, 1), 2.0) / sqrt(1 + pow(f / 19000, 8.0));
    }
    for (k = 0; k < N; k++)
        e->win[k] = sin(M_PI * (k + 0.5) / N);
    for (k = 0; k < NB; k++)
        e->awt[k] = k == 0 ? 0.0 : a_weight((double)k * fs / N);
    for (k = 0; k < EB_BANDS; k++)
        pink[k] = -3.0 * k;
    dbv(pink, pdb);
    e->ref = power(e, pdb, 0.0);
    e->ref_a = power_a(e, pdb);
    e->norm = N / (2 * sqrt(e->ref));
    e->maxn = (int)(fs * 0.6);
    free(e->rbuf[0]); free(e->rbuf[1]);
    e->rbuf[0] = (double *)calloc((size_t)(H + e->maxn), sizeof(double));
    e->rbuf[1] = (double *)calloc((size_t)(H + e->maxn), sizeof(double));
    if (!e->rbuf[0] || !e->rbuf[1])
        return 1;
    e->nev = 0; e->rk = 0; e->rpos = 0; e->rkey_cyc = -1; e->rkey_pat = -1;
    free_waves(e);
    return build_cue(e);
}

eb_engine *eb_engine_new(int fs, uint64_t seed)
{
    eb_engine *e = (eb_engine *)calloc(1, sizeof *e);
    int i;
    if (!e)
        return NULL;
    if (!lf_ready) {
        for (i = 0; i < EB_BANDS; i++)
            LF[i] = log2(BAND_HZ[i]);
        lf_ready = 1;
    }
    eb_rng_seed(&e->rng, seed);
    for (i = 0; i < EB_BANDS; i++)
        e->cur[i] = EB_DB_OFF;
    e->th_pos[0] = e->th_pos[1] = e->th_pos[2] = e->th_pos[3] = -1; e->th_wait = -1;
    e->dcur = 1.0; e->safe_g = 1.0; e->trim = 1.0; e->tcur = -1.0; e->swj = 1.0; e->cue_pos = -1;
    if (setup(e, fs)) {
        eb_engine_free(e);
        return NULL;
    }
    return e;
}

void eb_engine_free(eb_engine *e)
{
    if (!e)
        return;
    free_waves(e);
    free(e->rbuf[0]); free(e->rbuf[1]); free(e->cue_wave);
    free(e);
}

int eb_engine_set_rate(eb_engine *e, int fs)
{
    return setup(e, fs);
}

int eb_engine_set_chime_kind(eb_engine *e, int kind)
{
    if (kind < 0 || kind > 3)
        return 1;
    e->cue_kind = kind;
    return build_cue(e);
}

void eb_engine_request_chime(eb_engine *e) { e->cue_req = 1; }
int eb_engine_chiming(const eb_engine *e) { return e->cue_wait > 0 || e->cue_pos >= 0; }

void eb_engine_reset_layers(eb_engine *e)
{
    e->nev = 0; e->rkey_cyc = -1; e->swd = 0; e->bcur = 0;
}

double eb_engine_trim_for(const eb_engine *e, const double db[EB_BANDS], int loud)
{
    double v[EB_BANDS];
    dbv(db, v);
    return trim_of((eb_engine *)e, v, loud);
}

/* ---- layers ---- */
static void swell(eb_engine *e, const eb_swell *sw)
{
    double tgt = sw->on ? sw->depth : 0.0, w, ph;
    int i;
    e->swd += (tgt - e->swd) * 0.2;
    if (e->swd < 1e-3 && !sw->on)
        return;
    w = 2 * M_PI / (fmax(2.0, sw->period) * e->swj * e->fs);
    for (i = 0; i < H; i++) {
        double env;
        ph = e->swph + w * i;
        env = pow(0.5 - 0.5 * cos(ph), 1.4);
        env = (1 - e->swd) + e->swd * env;
        e->blk[0][i] *= env;
        e->blk[1][i] *= env;
    }
    e->swph += w * H;
    if (e->swph >= 2 * M_PI) {
        e->swph -= 2 * M_PI;
        e->swj = eb_rng_uniform(&e->rng, 0.8, 1.25);
    }
}

static void binaural(eb_engine *e, const eb_binaural *b)
{
    double tgt = b->on ? pow(10.0, b->level / 20) : 0.0, a0 = e->bcur, fl, fr, scale;
    int i;
    e->bcur = a0 + (tgt - a0) * 0.25;
    if (e->bcur < 1e-5 && a0 < 1e-5)
        return;
    fl = b->carrier - b->beat / 2;
    fr = b->carrier + b->beat / 2;
    scale = BIN_GAIN * eb_low_boost(b->carrier) / fmax(e->trim, 0.05);
    for (i = 0; i < H; i++) {
        double ramp = (a0 + (e->bcur - a0) * i / H) * scale, t = (double)i / e->fs;
        e->blk[0][i] += ramp * sin(e->phl + 2 * M_PI * fl * t);
        e->blk[1][i] += ramp * sin(e->phr + 2 * M_PI * fr * t);
    }
    e->phl = fmod(e->phl + 2 * M_PI * fl * H / e->fs, 2 * M_PI);
    e->phr = fmod(e->phr + 2 * M_PI * fr * H / e->fs, 2 * M_PI);
}

/* ---- rhythm sounds ---- */
static double *boxcar_valid(const double *x, int len, int k, int *out_len)
{
    int i, n = len - k + 1;
    double *c, *out;
    if (n <= 0 || k <= 0)
        return NULL;
    c = (double *)malloc((size_t)(len + 1) * sizeof(double));
    out = (double *)malloc((size_t)n * sizeof(double));
    if (!c || !out) {
        free(c); free(out);
        return NULL;
    }
    c[0] = 0.0;
    for (i = 0; i < len; i++)
        c[i + 1] = c[i] + x[i];
    for (i = 0; i < n; i++)
        out[i] = (c[i + k] - c[i]) / k;
    free(c);
    *out_len = n;
    return out;
}

static double *noise_box(eb_engine *e, int n, int ker)
{
    int len = n + ker - 1, i, ol;
    double *x = (double *)malloc((size_t)len * sizeof(double)), *y;
    if (!x)
        return NULL;
    for (i = 0; i < len; i++)
        x[i] = eb_rng_normal(&e->rng);
    y = boxcar_valid(x, len, ker, &ol);
    free(x);
    return y;
}

static double absmax(const double *w, int n)
{
    double m = 0.0;
    int i;
    for (i = 0; i < n; i++)
        if (fabs(w[i]) > m)
            m = fabs(w[i]);
    return m > 1e-9 ? m : 1e-9;
}

static void normalise(double *w, int n)
{
    double m = absmax(w, n);
    int i;
    for (i = 0; i < n; i++)
        w[i] /= m;
}

static int build_waves(eb_engine *e, const eb_rhythm *r)
{
    static const double kv[4] = {1.0, 0.72, 1.4, 2.0};
    static const double glide[2] = {-0.3, 0.45}, gdm[2] = {1.0, 0.95};
    static const double ck[6] = {0.6, 0.8, 1.0, 1.3, 1.7, 2.3}, cdm[6] = {1.0, 0.6, 0.8, 0.5, 0.4, 0.3};
    int fs = e->fs, i, j;
    free_waves(e);
    for (i = 0; i < 4; i++) {
        double f = r->tone * kv[i], d = fmax(0.002, r->decay / 1000.0 / sqrt(kv[i])), *nz, *w;
        int n = (int)fmin(e->maxn, fs * d * 6), ker = (int)(fs / (f * 2.5));
        if (ker < 1)
            ker = 1;
        w = (double *)malloc((size_t)n * sizeof(double));
        nz = noise_box(e, n, ker);
        if (!w || !nz) {
            free(w); free(nz);
            return 1;
        }
        normalise(nz, n);
        for (j = 0; j < n; j++) {
            double t = (double)j / fs, env = exp(-t / d) * (1 - exp(-t / 0.0015));
            double body = sin(2 * M_PI * f * t * (1 + 0.3 * exp(-t / (d * 0.5))));
            w[j] = env * (0.7 * body + 0.3 * nz[j]);
        }
        free(nz);
        normalise(w, n);
        e->waves[i] = w; e->wn[i] = n;
    }
    for (i = 0; i < 2; i++) {
        double f = r->tone, d = fmax(0.01, r->decay / 1000.0 * gdm[i]), cum = 0.0, *w, *nz, *rz, *kn, *ra;
        int n = (int)fmin(e->maxn, fs * d * 7), ker, k2;
        ker = (int)(fs / 300);
        if (ker > n / 2) ker = n / 2;
        if (ker < 1) ker = 1;
        k2 = (int)(fs / 1000);
        if (k2 > n / 2) k2 = n / 2;
        if (k2 < 1) k2 = 1;
        w = (double *)malloc((size_t)n * sizeof(double));
        nz = noise_box(e, n, ker);
        rz = noise_box(e, n, k2);
        kn = (double *)malloc((size_t)n * sizeof(double));
        ra = (double *)malloc((size_t)n * sizeof(double));
        if (!w || !nz || !rz || !kn || !ra) {
            free(w); free(nz); free(rz); free(kn); free(ra);
            return 1;
        }
        {
            double mz = absmax(nz, n), mr = absmax(rz, n);
            for (j = 0; j < n; j++) {
                double t = (double)j / fs;
                kn[j] = nz[j] / mz * exp(-t / 0.012);
                ra[j] = rz[j] / mr * exp(-t / 0.045);
            }
        }
        for (j = 0; j < n; j++) {
            double t = (double)j / fs, ph, body;
            cum += f * (1 + glide[i] * exp(-t / 0.018));
            ph = 2 * M_PI * cum / fs;
            body = (sin(ph) + 0.6 * sin(2 * ph) + 0.35 * sin(3 * ph)) * exp(-t / d);
            w[j] = (1 - exp(-t / 0.0015)) * (body / 1.95 + 0.6 * kn[j] + 0.12 * ra[j]);
        }
        free(nz); free(rz); free(kn); free(ra);
        normalise(w, n);
        e->thumps[i] = w; e->tn[i] = n;
    }
    for (i = 0; i < 6; i++) {
        double d = fmax(0.0012, r->decay / 1000.0 * cdm[i]), *nz, *w, *slow;
        int n = (int)fmin(fs * 0.09, fs * d * 6), ker = (int)(fs / (r->tone * ck[i] * 2.5)), lk, sl;
        if (ker < 1)
            ker = 1;
        nz = noise_box(e, n, ker);
        w = (double *)malloc((size_t)n * sizeof(double));
        if (!nz || !w) {
            free(nz); free(w);
            return 1;
        }
        lk = ker * 8 < n ? ker * 8 : n;
        {   /* nz -= boxcar(nz, lk, 'same')[:n] */
            int padlen = n + 2 * (lk - 1), ol, off = (lk - 1) / 2;
            double *pad = (double *)calloc((size_t)padlen, sizeof(double));
            if (!pad) {
                free(nz); free(w);
                return 1;
            }
            memcpy(pad + (lk - 1), nz, (size_t)n * sizeof(double));
            slow = boxcar_valid(pad, padlen, lk, &ol);
            free(pad);
            if (!slow) {
                free(nz); free(w);
                return 1;
            }
            sl = ol;
            for (j = 0; j < n; j++)
                if (off + j < sl)
                    nz[j] -= slow[off + j];
            free(slow);
        }
        for (j = 0; j < n; j++) {
            double t = (double)j / fs;
            w[j] = exp(-t / d) * (1 - exp(-t / 0.0004)) * nz[j];
        }
        free(nz);
        normalise(w, n);
        e->cwaves[i] = w; e->cn[i] = n;
    }
    e->wkey_tone = r->tone; e->wkey_decay = r->decay; e->wkey_fs = fs;
    e->waves_ready = 1;
    return 0;
}

/* ---- distant thunder (Storm) ----
 * A boom, not a swell: a hard low hit (attack 12 ms) followed by several more booms that roll after it at irregular times, each a little weaker,
 * and a long low tail. The sound is noise through low-passes at about 70 and 160 Hz, so it is felt in the chest more than heard. 9 s long. */
#define THUNDER_DB (2.0)
static int build_thunder(eb_engine *e, int variant)
{
    int n = (int)(e->fs * 9.0), i, k, nb = 0;
    double *w = (double *)malloc((size_t)n * sizeof(double)), p1[4] = {0, 0, 0, 0}, p2[2] = {0, 0}, a1, a2, mx = 0.0;
    double bt[10], ba[10], btau[10];
    if (!w)
        return 1;
    a1 = 1.0 - exp(-2 * M_PI * 70.0 / e->fs);
    a2 = 1.0 - exp(-2 * M_PI * 160.0 / e->fs);
    bt[0] = 0.0; ba[0] = 1.0; btau[0] = 0.9; nb = 1;                      /* the first, hardest boom */
    {
        double t = 0.0;
        while (nb < 10) {
            t += eb_rng_uniform(&e->rng, 0.35, 1.3);
            if (t > 7.0)
                break;
            bt[nb] = t;
            ba[nb] = fmax(0.15, 0.85 * exp(-t / 3.5)) * eb_rng_uniform(&e->rng, 0.6, 1.0);
            btau[nb] = eb_rng_uniform(&e->rng, 0.35, 0.8);
            nb++;
        }
    }
    for (i = 0; i < n; i++) {
        double t = (double)i / e->fs, y = eb_rng_normal(&e->rng), z, env = 0.35 * exp(-t / 3.0), x2;
        for (k = 0; k < 4; k++) {
            p1[k] += a1 * (y - p1[k]);
            y = p1[k];
        }
        x2 = eb_rng_normal(&e->rng);
        p2[0] += a2 * (x2 - p2[0]);
        p2[1] += a2 * (p2[0] - p2[1]);
        z = y * 1.0 + 0.6 * p2[1] * 4.0;
        for (k = 0; k < nb; k++)
            if (t >= bt[k]) {
                double u = t - bt[k];
                env += ba[k] * (1.0 - exp(-u / 0.012)) * exp(-u / btau[k]);          /* 12 ms attack */
            }
        if (t > 9.0 - 0.8)
            env *= fmax(0.0, (9.0 - t) / 0.8);
        w[i] = env * z;
    }
    for (i = 0; i < n; i++)
        if (fabs(w[i]) > mx)
            mx = fabs(w[i]);
    if (mx < 1e-12)
        mx = 1e-12;
    for (i = 0; i < n; i++)
        w[i] /= mx;
    {
        float *f = (float *)malloc((size_t)n * sizeof(float));
        if (!f) {
            free(w);
            return 1;
        }
        for (i = 0; i < n; i++)
            f[i] = (float)w[i];
        free(w);
        free(e->th_wave[variant]);
        e->th_wave[variant] = f;
    }
    e->th_n = n;
    return 0;
}

static void thunder(eb_engine *e, const eb_rhythm *r)
{
    int i, v;
    double g;
    if (!r->on || r->pattern != EB_RH_STORM) {
        e->th_pos[0] = e->th_pos[1] = e->th_pos[2] = e->th_pos[3] = -1;
        e->th_wait = -1;
        return;
    }
    {   /* one more of the pre-rendered variants per block until all are ready: no long pause at the start */
        int q;
        for (q = 0; q < TH_VARIANTS; q++)
            if (!e->th_wave[q]) {
                if (build_thunder(e, q))
                    return;
                break;
            }
        if (!e->th_wave[0])
            return;
    }
    if (e->th_wait < 0)
        e->th_wait = (int)(eb_rng_uniform(&e->rng, 2.0, 4.0) * e->fs / H);         /* the first one comes after 2-4 s */
    if (--e->th_wait <= 0) {                                                        /* a new one every 3-5 s, overlapping the last */
        for (v = 0; v < 4; v++)
            if (e->th_pos[v] < 0) {
                e->th_pos[v] = 0;
                e->th_pan[v] = eb_rng_uniform(&e->rng, -0.5, 0.5);
                {   /* random strength: many soft ones (as in b11), some medium, a few loud */
                    double u = eb_rng_uniform(&e->rng, 0.0, 1.0);
                    e->th_gain[v] = pow(10.0, (u < 0.4 ? eb_rng_uniform(&e->rng, -3.0, 1.0) : (u < 0.75 ? eb_rng_uniform(&e->rng, 2.0, 6.0) : eb_rng_uniform(&e->rng, 7.0, 11.0))) / 20.0);
                }
                {
                    int q, ready = 0, pick;
                    for (q = 0; q < TH_VARIANTS; q++)
                        ready += e->th_wave[q] != NULL;
                    pick = (int)eb_rng_uniform(&e->rng, 0.0, (double)ready);
                    e->th_var[v] = pick >= ready ? ready - 1 : pick;
                }
                break;
            }
        {   double u = eb_rng_uniform(&e->rng, 0.0, 1.0);                      /* 2 to 7 s, more often short */
            e->th_wait = (int)((2.0 + 5.0 * u * u) * e->fs / H);
        }
    }
    g = pow(10.0, THUNDER_DB / 20) * eb_low_boost(80.0) / fmax(e->trim, 0.05);
    for (v = 0; v < 4; v++) {
        double gl, gr;
        if (e->th_pos[v] < 0)
            continue;
        gl = g * e->th_gain[v] * (1 - fmax(0.0, e->th_pan[v]));
        gr = g * e->th_gain[v] * (1 + fmin(0.0, e->th_pan[v]));
        for (i = 0; i < H && e->th_pos[v] + i < e->th_n; i++) {
            e->blk[0][i] += e->th_wave[e->th_var[v]][e->th_pos[v] + i] * gl;
            e->blk[1][i] += e->th_wave[e->th_var[v]][e->th_pos[v] + i] * gr;
        }
        e->th_pos[v] += H;
        if (e->th_pos[v] >= e->th_n)
            e->th_pos[v] = -1;
    }
}

static void radd(eb_engine *e, int i, const double *w, int n, double a, double pan)
{
    int j, total = H + e->maxn;
    double gl = a * (1 - fmax(0.0, pan)), gr = a * (1 + fmin(0.0, pan));
    if (i < 0)
        return;
    for (j = 0; j < n && i + j < total; j++) {
        e->rbuf[0][i + j] += w[j] * gl;
        e->rbuf[1][i + j] += w[j] * gr;
    }
}

static void rhythm(eb_engine *e, const eb_rhythm *r)
{
    int i;
    if (r->on) {
        double gain = pow(10.0, r->level / 20) * 2.4 * eb_low_boost(r->tone) / fmax(e->trim, 0.05);
        if (!e->waves_ready || e->wkey_tone != r->tone || e->wkey_decay != r->decay || e->wkey_fs != e->fs)
            if (build_waves(e, r))
                return;
        if (r->pattern == EB_RH_CRACKLE) {
            int cnt = eb_rng_poisson(&e->rng, fmax(0.0, r->drops) * H / e->fs);
            while (cnt-- > 0) {
                int pos = eb_rng_int(&e->rng, 0, H), reps = 1 + (eb_rng_uniform01(&e->rng) < 0.2 ? eb_rng_int(&e->rng, 1, 4) : 0), q;
                double a = pow(eb_rng_uniform01(&e->rng), 2.2) * 0.9 + 0.08, pan = eb_rng_uniform(&e->rng, -0.7, 0.7);
                for (q = 0; q < reps; q++) {
                    int wi = eb_rng_int(&e->rng, 0, 6);
                    radd(e, pos, e->cwaves[wi], e->cn[wi], a * gain, pan);
                    pos += eb_rng_int(&e->rng, (int)(e->fs * 0.004), (int)(e->fs * 0.04));
                    a *= 0.7;
                }
            }
        } else if (r->pattern == EB_RH_DROPS || r->pattern == EB_RH_STORM) {
            int cnt = eb_rng_poisson(&e->rng, fmax(0.0, r->drops) * H / e->fs);
            while (cnt-- > 0) {
                int pos = eb_rng_int(&e->rng, 0, H), wi = eb_rng_int(&e->rng, 0, 4);
                double a = eb_rng_uniform(&e->rng, 0.25, 1.0) * gain, pan = eb_rng_uniform(&e->rng, -0.6, 0.6);
                radd(e, pos, e->waves[wi], e->wn[wi], a, pan);
            }
        } else {
            static const double s_off[1] = {0.0}, s_a[1] = {1.0}, s_p[1] = {0.0};
            static const double d_off[2] = {0.0, 0.22}, d_a[2] = {1.0, 0.8}, d_p[2] = {-0.3, 0.3};
            static const double t_off[4] = {0.0, 3.0 / 26, 10.0 / 26, 0.5}, t_a[4] = {1.0, 0.92, 0.97, 0.9}, t_p[4] = {-0.15, 0.15, -0.15, 0.15};
            static const double h_off[2] = {0.0, 0.26}, h_a[2] = {1.0, 0.7}, h_p[2] = {0.0, 0.0};
            const double *off, *am, *pn;
            int np, keep = 0;
            double cyc = e->fs * 60.0 / fmax(5.0, r->bpm);
            switch (r->pattern) {
            case EB_RH_DOUBLE: off = d_off; am = d_a; pn = d_p; np = 2; break;
            case EB_RH_TRAIN: off = t_off; am = t_a; pn = t_p; np = 4; break;
            case EB_RH_HEARTBEAT: off = h_off; am = h_a; pn = h_p; np = 2; break;
            default: off = s_off; am = s_a; pn = s_p; np = 1; break;
            }
            if (e->rkey_cyc != (int)nearbyint(cyc) || e->rkey_pat != r->pattern) {
                e->rkey_cyc = (int)nearbyint(cyc);
                e->rkey_pat = r->pattern;
                e->nev = 0;
                e->rk = (int)floor(e->rpos / cyc) + 1;
            }
            while (e->rk * cyc < e->rpos + H) {
                for (i = 0; i < np && e->nev < MAX_EVENTS; i++) {
                    e->ev[e->nev].ht = (int)((e->rk + off[i]) * cyc);
                    e->ev[e->nev].a = am[i];
                    e->ev[e->nev].p = pn[i];
                    e->nev++;
                }
                e->rk++;
            }
            for (i = 0; i < e->nev; i++) {
                event ev = e->ev[i];
                if (ev.ht < e->rpos)
                    continue;
                if (ev.ht < e->rpos + H) {
                    int ti = ev.a >= 0.95 ? 0 : 1;
                    if (r->pattern == EB_RH_TRAIN)
                        radd(e, (int)(ev.ht - e->rpos), e->thumps[ti], e->tn[ti], ev.a * gain, ev.p);
                    else
                        radd(e, (int)(ev.ht - e->rpos), e->waves[0], e->wn[0], ev.a * gain, ev.p);
                } else {
                    e->ev[keep++] = ev;
                }
            }
            e->nev = keep;
        }
    } else {
        e->nev = 0;
        e->rkey_cyc = -1;
    }
    e->rpos += H;
    for (i = 0; i < H; i++) {
        e->blk[0][i] += e->rbuf[0][i];
        e->blk[1][i] += e->rbuf[1][i];
    }
    memmove(e->rbuf[0], e->rbuf[0] + H, (size_t)e->maxn * sizeof(double));
    memmove(e->rbuf[1], e->rbuf[1] + H, (size_t)e->maxn * sizeof(double));
    memset(e->rbuf[0] + e->maxn, 0, (size_t)H * sizeof(double));
    memset(e->rbuf[1] + e->maxn, 0, (size_t)H * sizeof(double));
}

/* ---- one hop of synthesis: noise plus layers into e->blk ---- */
static int sig(eb_engine *e, const double *g, double *out)
{
    int k;
    for (k = 0; k < NB; k++) {
        double a = eb_rng_normal(&e->rng), b = eb_rng_normal(&e->rng);
        e->re[k] = g[k] * a;
        e->im[k] = g[k] * b;
    }
    e->re[0] = 0.0; e->im[0] = 0.0;
    if (eb_irfft(e->re, e->im, N, out, e->fftbuf))
        return 1;
    for (k = 0; k < N; k++)
        out[k] *= e->win[k];
    return 0;
}

static int hop(eb_engine *e, const double *cur, double tape, double width, const eb_swell *sw, const eb_binaural *bin, const eb_rhythm *rh)
{
    double g[NB], k = 1 / sqrt(1 + width * width), y[2][N];
    int i;
    amp(e, cur, tape, g);
    if (sig(e, g, e->mid))
        return 1;
    if (width > 0 && sig(e, g, e->side))
        return 1;
    for (i = 0; i < N; i++) {
        double m = e->mid[i], s = width > 0 ? e->side[i] : 0.0;
        y[0][i] = k * (m + width * s);
        y[1][i] = k * (m - width * s);
    }
    for (i = 0; i < H; i++) {
        e->blk[0][i] = (y[0][i] + e->tail[0][i]) * e->norm;
        e->blk[1][i] = (y[1][i] + e->tail[1][i]) * e->norm;
        e->tail[0][i] = y[0][H + i];
        e->tail[1][i] = y[1][H + i];
    }
    swell(e, sw);
    binaural(e, bin);
    rhythm(e, rh);
    thunder(e, rh);
    return 0;
}

/* ---- level rules ---- */
static double level_slew(int playing, int fade_on, int slow, int rising, double vol)
{
    if (playing) {
        double a = rising ? (slow ? 0.05 : 0.15) : 0.12;
        if (vol > WARN && rising)
            a = 0.0164;
        return a;
    }
    return fade_on ? 0.06 : 0.3;
}

static double duck_step(double dcur, int chime, int duck_media)
{
    double dt = (chime || duck_media) ? 0.5 : 1.0;
    return dcur + (dt - dcur) * (dt < dcur ? (chime ? 0.5 : 0.08) : 0.03);
}

static int cue_block(eb_engine *e, double *blk)
{
    int i, n;
    if (e->cue_req) {
        e->cue_req = 0; e->cue_wait = 2; e->cue_pos = -1;
    }
    if (e->cue_wait > 0) {
        e->cue_wait--;
        if (e->cue_wait == 0)
            e->cue_pos = 0;
        return 0;
    }
    if (e->cue_pos < 0)
        return 0;
    n = e->cue_n - e->cue_pos;
    for (i = 0; i < H; i++)
        blk[i] = i < n ? e->cue_wave[e->cue_pos + i] : 0.0;
    e->cue_pos += H;
    if (e->cue_pos >= e->cue_n)
        e->cue_pos = -1;
    return 1;
}

static void safe(eb_engine *e, double h[2][H], double level)
{
    double s = 0.0, r, g, g0;
    int i, ok = 1;
    for (i = 0; i < H; i++) {
        if (!isfinite(h[0][i]) || !isfinite(h[1][i]))
            ok = 0;
    }
    if (!ok) {
        memset(h, 0, sizeof(double) * 2 * H);
    }
    for (i = 0; i < H; i++)
        s += h[0][i] * h[0][i] + h[1][i] * h[1][i];
    r = sqrt(s / (2.0 * H));
    g = r > 0 ? fmin(1.0, SAFE_RMS * level / r) : 1.0;
    g = fmin(g, e->safe_g + 0.05);
    g0 = g < 0.5 * e->safe_g ? g : e->safe_g;
    e->safe_g = g;
    if (g0 == 1.0 && g == 1.0)
        return;
    for (i = 0; i < H; i++) {
        double k = g0 + (g - g0) * i / H;
        h[0][i] *= k;
        h[1][i] *= k;
    }
}

/* The loudness trim (what keeps the perceived level constant from preset to preset) is computed here from the bands that are actually
 * sounding, block by block, and applied on its own, not through the slow volume smoothing. With a preset gliding in, the level then
 * follows the spectrum all the way instead of lagging behind it (the Python engine, which sets the trim at once and lets the level catch
 * up, can overshoot by several dB on some changes). In steady state the result is the same as before. */
/* The engine never trusts its caller: every parameter is brought into its documented range here, once, with NaN landing on the quiet side.
 * The interface already clamps, but a wrong value must never reach the speakers as noise or as a crash. */
static void clean_params(eb_engine_params *c, const eb_engine_params *p)
{
    int i;
    *c = *p;
    for (i = 0; i < EB_BANDS; i++)
        c->target_db[i] = eb_clamp(p->target_db[i], EB_DB_OFF, 0.0);
    c->vol = eb_clamp(p->vol, 0.0, 1.0);
    c->width = eb_clamp(p->width, 0.0, 2.5);
    c->tape = eb_clamp(p->tape, -1.0, 1.0);
    c->wind = eb_clamp(p->wind, 0.0, 1.0);
    c->bin.carrier = eb_clamp(p->bin.carrier, 40, 1000);
    c->bin.beat = eb_clamp(p->bin.beat, 0.5, 40);
    c->bin.level = eb_clamp(p->bin.level, -60, 0);
    c->sw.depth = eb_clamp(p->sw.depth, 0, 1);
    c->sw.period = eb_clamp(p->sw.period, 2, 60);
    c->rh.pattern = (int)eb_clamp(p->rh.pattern, 0, EB_RH_STORM);
    c->rh.bpm = eb_clamp(p->rh.bpm, 5, 240);
    c->rh.drops = eb_clamp(p->rh.drops, 0, 300);
    c->rh.tone = eb_clamp(p->rh.tone, 30, 8000);
    c->rh.decay = eb_clamp(p->rh.decay, 2, 600);
    c->rh.level = eb_clamp(p->rh.level, -60, 0);
}

int eb_engine_step(eb_engine *e, const eb_engine_params *caller, float *out)
{
    double mt, mn, dn, ramp, duck, cue[H], tn, trim_ramp;
    int i, chime, has_cue;
    eb_engine_params clean;
    const eb_engine_params *p = &clean;
    clean_params(&clean, caller);
    mt = p->playing ? RMS_MAX * p->vol * p->vol * p->wind : 0.0;
    if (mt == 0 && e->mcur < 1e-5) {
        e->mcur = 0.0;
        memcpy(e->cur, p->target_db, sizeof e->cur);       /* already final levels: EB_DB_OFF for a band that is off */
        e->tcur = trim_of(e, e->cur, p->loud);
        memset(out, 0, sizeof(float) * 2 * H);
        return 0;
    }
    for (i = 0; i < EB_BANDS; i++)
        e->cur[i] += (p->target_db[i] - e->cur[i]) * (p->slew_active ? 0.08 : 0.35);
    tn = trim_of(e, e->cur, p->loud);
    if (e->tcur < 0)
        e->tcur = tn;
    e->trim = tn;
    mn = e->mcur + (mt - e->mcur) * level_slew(p->playing, p->fade_on, p->fade_on || p->safe_active, mt > e->mcur, p->vol);
    chime = eb_engine_chiming(e);
    dn = duck_step(e->dcur, chime, p->duck_media);
    if (hop(e, e->cur, p->tape, p->width, &p->sw, &p->bin, &p->rh))
        return -1;
    has_cue = cue_block(e, cue);
    for (i = 0; i < H; i++) {
        ramp = e->mcur + (mn - e->mcur) * i / H;
        duck = e->dcur + (dn - e->dcur) * i / H;
        trim_ramp = e->tcur + (tn - e->tcur) * i / H;
        e->blk[0][i] *= ramp * duck * trim_ramp;
        e->blk[1][i] *= ramp * duck * trim_ramp;
        if (has_cue) {
            e->blk[0][i] += cue[i] * ramp;
            e->blk[1][i] += cue[i] * ramp;
        }
    }
    safe(e, e->blk, fmax(e->mcur, mn));        /* the level the volume asks for, without the trim */
    e->mcur = mn;
    e->dcur = dn;
    e->tcur = tn;
    for (i = 0; i < H; i++) {
        out[2 * i] = (float)tanh(e->blk[0][i]);
        out[2 * i + 1] = (float)tanh(e->blk[1][i]);
    }
    return 1;
}

int eb_engine_render_block(eb_engine *e, const double db[EB_BANDS], int loud, double tape, double width, const eb_binaural *bin,
                           const eb_swell *sw, const eb_rhythm *rh, double fade, float *out)
{
    double v[EB_BANDS], gain;
    int i;
    dbv(db, v);
    memcpy(e->cur, v, sizeof v);
    e->trim = trim_of(e, v, loud);
    gain = 0.1 * e->trim;
    if (hop(e, e->cur, tape, width, sw, bin, rh))
        return 1;
    for (i = 0; i < H; i++) {
        e->blk[0][i] *= gain * fade;
        e->blk[1][i] *= gain * fade;
    }
    safe(e, e->blk, 0.1 * fade);
    for (i = 0; i < H; i++) {
        out[2 * i] = (float)tanh(e->blk[0][i]);
        out[2 * i + 1] = (float)tanh(e->blk[1][i]);
    }
    return 0;
}
