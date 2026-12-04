/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Small fast PRNG (xoshiro256**), seedable so tests are reproducible, with the distributions the engine needs. */
#ifndef EB_RNG_H
#define EB_RNG_H

#include <stdint.h>
#include "eb.h"

typedef struct { uint64_t s[4]; int have_spare; double spare; } eb_rng;

void eb_rng_seed(eb_rng *r, uint64_t seed);
uint64_t eb_rng_u64(eb_rng *r);
double eb_rng_uniform01(eb_rng *r);                 /* [0, 1) */
double eb_rng_uniform(eb_rng *r, double lo, double hi);
int eb_rng_int(eb_rng *r, int lo, int hi);          /* lo <= v < hi (hi > lo) */
double eb_rng_normal(eb_rng *r);                    /* mean 0, standard deviation 1 */
int eb_rng_poisson(eb_rng *r, double lambda);

#endif
