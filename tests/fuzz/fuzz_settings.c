/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Fuzz entry for the settings parser (libFuzzer style):
 *   clang -g -fsanitize=fuzzer,address,undefined -o build/fuzz_settings tests/fuzz/fuzz_settings.c src/settings.c src/app.c \
 *         src/rng.c src/theme.c src/view.c src/canvas.c src/gfx.c src/engine.c src/fft.c -lm && build/fuzz_settings
 * The parser must never crash, read out of bounds, or leave a value out of range. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "../../src/settings.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static eb_app a;
    eb_prefs p;
    int i;
    eb_app_init(&a, 0, 1);
    eb_prefs_default(&p);
    eb_settings_parse((const char *)data, size, &a, &p);
    if (!(a.vol >= 0 && a.vol <= 1) || a.n_user < 0 || a.n_user > EB_MAX_USER_PRESETS)
        abort();
    for (i = 0; i < EB_BANDS; i++)
        if (!(a.db[i] >= -60 && a.db[i] <= 0))
            abort();
    return 0;
}
