/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include "rng.h"

static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

static uint64_t splitmix(uint64_t *x)
{
    uint64_t z = (*x += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

void eb_rng_seed(eb_rng *r, uint64_t seed)
{
    int i;
    for (i = 0; i < 4; i++)
        r->s[i] = splitmix(&seed);
    r->have_spare = 0;
    r->spare = 0.0;
}

uint64_t eb_rng_u64(eb_rng *r)
{
    uint64_t res = rotl(r->s[1] * 5, 7) * 9, t = r->s[1] << 17;
    r->s[2] ^= r->s[0];
    r->s[3] ^= r->s[1];
    r->s[1] ^= r->s[2];
    r->s[0] ^= r->s[3];
    r->s[2] ^= t;
    r->s[3] = rotl(r->s[3], 45);
    return res;
}

double eb_rng_uniform01(eb_rng *r)
{
    return (double)(eb_rng_u64(r) >> 11) * (1.0 / 9007199254740992.0);
}

double eb_rng_uniform(eb_rng *r, double lo, double hi)
{
    return lo + (hi - lo) * eb_rng_uniform01(r);
}

int eb_rng_int(eb_rng *r, int lo, int hi)
{
    uint64_t span;
    if (hi <= lo)
        return lo;
    span = (uint64_t)(hi - lo);
    return lo + (int)(eb_rng_u64(r) % span);
}

double eb_rng_normal(eb_rng *r)
{
    double u, v, s;
    if (r->have_spare) {
        r->have_spare = 0;
        return r->spare;
    }
    do {
        u = eb_rng_uniform01(r) * 2.0 - 1.0;
        v = eb_rng_uniform01(r) * 2.0 - 1.0;
        s = u * u + v * v;
    } while (s >= 1.0 || s == 0.0);
    s = sqrt(-2.0 * log(s) / s);
    r->spare = v * s;
    r->have_spare = 1;
    return u * s;
}

int eb_rng_poisson(eb_rng *r, double lambda)
{
    if (lambda <= 0.0)
        return 0;
    if (lambda < 30.0) {                        /* Knuth */
        double l = exp(-lambda), p = 1.0;
        int k = 0;
        do {
            k++;
            p *= eb_rng_uniform01(r);
        } while (p > l);
        return k - 1;
    } else {                                     /* normal approximation, enough for a few hundred events a second */
        double v = lambda + sqrt(lambda) * eb_rng_normal(r) + 0.5;
        return v < 0.0 ? 0 : (int)v;
    }
}
