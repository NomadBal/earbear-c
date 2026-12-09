/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Shared constants. No Windows headers here: this file is included by the pure modules too. */
#ifndef EB_H
#define EB_H

#ifndef EB_VERSION
#define EB_VERSION "0.1.0.0-dev"
#endif

#define EB_BANDS 10            /* noise bands, one slider each */
#define EB_MAX_USER_PRESETS 10 /* same limit as the Python EarBear */

/* The one clamp of the program. A NaN gives lo, so a broken value can never get through as "loud": every caller picks lo as the quiet side. */
static inline double eb_clamp(double v, double lo, double hi) { return !(v >= lo) ? lo : (v > hi ? hi : v); }
/* Seconds to a whole number without undefined behaviour on huge or NaN values. */
static inline int eb_secs(double v) { return (int)eb_clamp(v, -2147483000.0, 2147483000.0); }

#endif
