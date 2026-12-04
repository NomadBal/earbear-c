/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Renders test sounds with src/engine.c into raw float32 files (stereo, 44100 Hz) so that tools/check_engine.py can
 * compare their level and spectrum with the Python Engine. Usage: engine_dump <folder> */
#include <stdio.h>
#include <string.h>
#include "../src/engine.h"

typedef struct {
    const char *name;
    double db[EB_BANDS];
    double tape, width;
    eb_binaural bin;
    eb_swell sw;
    eb_rhythm rh;
} test_case;

#define M EB_DB_MIN

static const test_case CASES[] = {
    {"pink", {0, -3, -6, -9, -12, -15, -18, -21, -24, -27}, 0.0, 1.0, {0, 220, 10, -22}, {0, 0.5, 10}, {0, EB_RH_TRAIN, 54, 40, 160, 70, -10}},
    {"brown_tape", {0, -6, -12, -18, -24, -30, -36, -42, -48, -54}, 0.3, 0.4, {0, 220, 10, -22}, {0, 0.5, 10}, {0, EB_RH_TRAIN, 54, 40, 160, 70, -10}},
    {"infra_mono", {0, -4, -14, -40, M, M, M, M, M, M}, 0.0, 0.0, {0, 220, 10, -22}, {0, 0.5, 10}, {0, EB_RH_TRAIN, 54, 40, 160, 70, -10}},
    {"binaural", {-30, -30, -30, -30, -30, -30, -30, -30, -30, -30}, 0.0, 1.0, {1, 220, 10, -22}, {0, 0.5, 10}, {0, EB_RH_TRAIN, 54, 40, 160, 70, -10}},
    {"swell", {-2, -3, -5, -9, -14, -21, -28, -38, -50, M}, 0.0, 1.0, {0, 220, 10, -22}, {1, 0.65, 9}, {0, EB_RH_TRAIN, 54, 40, 160, 70, -10}},
    {"drops", {M, -48, -34, -20, -9, -3, -1, -2, -6, -14}, 0.0, 1.0, {0, 220, 10, -22}, {0, 0.5, 10}, {1, EB_RH_DROPS, 54, 70, 2400, 16, -25}},
    {"crackle", {-3, -5, -8, -12, -17, -24, -33, -44, -58, M}, 0.0, 1.0, {0, 220, 10, -22}, {1, 0.2, 8}, {1, EB_RH_CRACKLE, 54, 9, 2200, 9, -6}},
    {"train", {0, -3, -7, -13, -21, -31, -43, -58, M, M}, 0.0, 1.0, {0, 220, 10, -22}, {1, 0.14, 6}, {1, EB_RH_TRAIN, 46, 40, 64, 42, -6}},
    {"heartbeat", {0, -5, -11, -18, -26, -36, -48, M, M, M}, 0.0, 1.0, {0, 220, 10, -22}, {0, 0.5, 10}, {1, EB_RH_HEARTBEAT, 64, 40, 58, 110, -8}},
};

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    size_t i;
    int b;
    static float blk[EB_HOP * 2];
    for (i = 0; i < sizeof CASES / sizeof CASES[0]; i++) {
        char path[512];
        FILE *f;
        eb_engine *e = eb_engine_new(44100, 12345u + (uint64_t)i);
        if (!e)
            return 1;
        snprintf(path, sizeof path, "%s/%s.f32", dir, CASES[i].name);
        f = fopen(path, "wb");
        if (!f)
            return 1;
        for (b = 0; b < 200; b++) {
            if (eb_engine_render_block(e, CASES[i].db, 0, CASES[i].tape, CASES[i].width, &CASES[i].bin, &CASES[i].sw, &CASES[i].rh, 1.0, blk))
                return 2;
            fwrite(blk, sizeof(float), EB_HOP * 2, f);
        }
        fclose(f);
        eb_engine_free(e);
    }
    return 0;
}
