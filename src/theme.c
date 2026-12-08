/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <string.h>
#include "theme.h"

#define C(h) { (uint8_t)(((h) >> 16) & 255), (uint8_t)(((h) >> 8) & 255), (uint8_t)((h) & 255) }

const eb_theme EB_THEME_DARK = {
    C(0x202020), C(0x2b2b2b), C(0x3a3a3a), C(0x4a4a4a), C(0xffffff), C(0xe2e2e2), C(0x9d9d9d), C(0x60cdff), C(0xff7b86),
    C(0x4f4f4f), C(0xe8e8e8), C(0xf0c75e), C(0xff8f98), C(0x777777), C(0x2f2f2f), C(0x363636), C(0x4f4f4f), C(0xffffff),
    C(0x06121a), C(0xf2f2f2), C(0x9a9a9a), C(0x2c2c2c), C(0xffffff), 0
};

/* OLED: pure black background, the dark theme's colours, the accent turned from light blue to violet */
const eb_theme EB_THEME_OLED = {
    C(0x000000), C(0x0b0b0b), C(0x161616), C(0x2a2a2a), C(0xffffff), C(0xe2e2e2), C(0x9d9d9d), C(0xb48cff), C(0xff7b86),
    C(0x3a3a3a), C(0xe8e8e8), C(0xf0c75e), C(0xff8f98), C(0x777777), C(0x111111), C(0x181818), C(0x3a3a3a), C(0xffffff),
    C(0x120a1f), C(0xf2f2f2), C(0x9a9a9a), C(0x141414), C(0xffffff), 0
};

const eb_theme EB_THEME_LIGHT = {
    C(0xf3f3f3), C(0xffffff), C(0xe6e6e6), C(0xcfcfcf), C(0x1a1a1a), C(0x2f2f2f), C(0x6a6a6a), C(0x0067c0), C(0xc42b1c),
    C(0xc9c9c9), C(0x8a8a8a), C(0xb7791f), C(0xd13438), C(0xacacac), C(0xfbfbfb), C(0xfdfdfd), C(0xcdcdcd), C(0x1a1a1a),
    C(0xffffff), C(0xffffff), C(0x737373), C(0xf9f9f9), C(0x1a1a1a), 1
};

eb_rgb eb_mix(eb_rgb a, eb_rgb b, double t)
{
    eb_rgb o;
    o.r = (uint8_t)(int)(a.r + (b.r - a.r) * t);
    o.g = (uint8_t)(int)(a.g + (b.g - a.g) * t);
    o.b = (uint8_t)(int)(a.b + (b.b - a.b) * t);
    return o;
}

eb_rgb eb_lighter(eb_rgb c, double k)
{
    eb_rgb o;
    o.r = (uint8_t)(int)(c.r + (255 - c.r) * k);
    o.g = (uint8_t)(int)(c.g + (255 - c.g) * k);
    o.b = (uint8_t)(int)(c.b + (255 - c.b) * k);
    return o;
}

static void hsv_rgb(double h, double s, double v, double out[3])
{
    int i = (int)(h * 6) % 6;
    double f = h * 6 - (int)(h * 6), p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i) {
    case 0: out[0] = v; out[1] = t; out[2] = p; break;
    case 1: out[0] = q; out[1] = v; out[2] = p; break;
    case 2: out[0] = p; out[1] = v; out[2] = t; break;
    case 3: out[0] = p; out[1] = q; out[2] = v; break;
    case 4: out[0] = t; out[1] = p; out[2] = v; break;
    default: out[0] = v; out[1] = p; out[2] = q; break;
    }
}

void eb_band_colors(eb_rgb out[EB_BANDS])
{
    int i;
    for (i = 0; i < EB_BANDS; i++) {
        double hue = 6 + i * (272 - 6) / 9.0, rgb[3];
        hsv_rgb(hue / 360.0, 0.62, 0.9 - 0.12 * exp(-pow((hue - 95) / 45, 2.0)), rgb);
        out[i].r = (uint8_t)nearbyint(rgb[0] * 255);
        out[i].g = (uint8_t)nearbyint(rgb[1] * 255);
        out[i].b = (uint8_t)nearbyint(rgb[2] * 255);
    }
}

const char *const EB_PRESET_NAMES[EB_PRESETS_N] = {"Brown", "Pink", "White", "Grey", "Infra", "Ultra", "Voice mask",
                                                  "Sea", "Rain", "Train", "Airplane", "Fireplace", "Heartbeat", "Storm", "Sweep"};

static const eb_rgb PRESET_RGB[EB_PRESETS_N] = {
    C(0x9a6232), C(0xff8fc7), C(0xeef3fa), C(0x98a2b3), C(0xd2483c), C(0xa276ff), C(0x3cc9b3),
    C(0x1fa8cc), C(0x7aa0d0), C(0xdca546), C(0x9aa8ff), C(0xff8a2a), C(0xe0486a), C(0x5a78b4), C(0x9be15d)
};

eb_rgb eb_preset_color(const eb_theme *th, const char *name)
{
    int i;
    eb_rgb light_white = C(0x8c99ae);
    if (th && th->light && !strcmp(name, "White"))
        return light_white;
    for (i = 0; i < EB_PRESETS_N; i++)
        if (!strcmp(name, EB_PRESET_NAMES[i]))
            return PRESET_RGB[i];
    return PRESET_RGB[0];
}

static uint32_t crc32_of(const char *s)
{
    uint32_t crc = 0xffffffffu;
    int k;
    for (; *s; s++) {
        crc ^= (uint8_t)*s;
        for (k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

eb_rgb eb_name_color(const char *name)
{
    double h = (crc32_of(name) % 360) / 60.0, v = 0.88, sat = 0.55, c = v * sat, x, m, r, g, b;
    eb_rgb o;
    x = c * (1 - fabs(fmod(h, 2.0) - 1));
    switch ((int)h % 6) {
    case 0: r = c; g = x; b = 0; break;
    case 1: r = x; g = c; b = 0; break;
    case 2: r = 0; g = c; b = x; break;
    case 3: r = 0; g = x; b = c; break;
    case 4: r = x; g = 0; b = c; break;
    default: r = c; g = 0; b = x; break;
    }
    m = v - c;
    o.r = (uint8_t)(int)((r + m) * 255);
    o.g = (uint8_t)(int)((g + m) * 255);
    o.b = (uint8_t)(int)((b + m) * 255);
    return o;
}
