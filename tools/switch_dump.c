/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays Brown steadily, then switches to the Rain scene (bands, trim and rhythm layer at once, like a click on the Rain chip)
 * and prints peak and rms of every block, so tools/check_switch.py can compare with the Python Engine. Usage: switch_dump [vol] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/engine.h"

int main(int argc, char **argv)
{
    static const double pink[EB_BANDS] = {0, -6, -12, -18, -24, -30, -36, -42, -48, -54};
    static const double rain[EB_BANDS] = {-90, -48, -34, -20, -9, -3, -1, -2, -6, -14};
    double vol = argc > 1 ? atof(argv[1]) : 0.35;
    eb_engine *e = eb_engine_new(44100, 3);
    eb_engine_params p;
    static float o[EB_HOP * 2];
    int b, i;
    memset(&p, 0, sizeof p);
    memcpy(p.target_db, pink, sizeof pink);
    p.vol = vol; p.width = 1; p.wind = 1; p.playing = 1; p.fade_on = 1;
    p.bin.carrier = 220; p.bin.beat = 10; p.bin.level = -22; p.sw.depth = 0.5; p.sw.period = 10;
    p.rh.pattern = EB_RH_DROPS; p.rh.bpm = 54; p.rh.drops = 40; p.rh.tone = 160; p.rh.decay = 70; p.rh.level = -10;
    p.trim = eb_engine_trim_for(e, pink);
    for (b = 0; b < 160; b++) {
        double pk = 0, s = 0;
        if (b == 120) {
            memcpy(p.target_db, rain, sizeof rain);
            p.trim = eb_engine_trim_for(e, rain);
            p.slew_active = 1;
            p.rh.on = 1; p.rh.drops = 70; p.rh.tone = 2400; p.rh.decay = 16; p.rh.level = -25;
        }
        if (b == 120 + 35) p.slew_active = 0;
        eb_engine_step(e, &p, o);
        for (i = 0; i < EB_HOP * 2; i++) { pk = fmax(pk, fabs(o[i])); s += (double)o[i] * o[i]; }
        printf("%d %.5f %.5f\n", b, pk, sqrt(s / (EB_HOP * 2)));
    }
    return 0;
}
