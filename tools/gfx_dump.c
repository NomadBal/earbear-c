/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Writes the shapes of src/gfx.c as raw RGBA files (name.w.h.rgba) into the folder given as argument, so that
 * tools/check_gfx.py can compare them byte for byte with the numpy helpers of the Python EarBear. */
#include <stdio.h>
#include <string.h>
#include "../src/gfx.h"

static int dump(const char *dir, const char *name, eb_img *im)
{
    char path[512];
    FILE *f;
    if (!im)
        return 1;
    snprintf(path, sizeof path, "%s/%s.%d.%d.rgba", dir, name, im->w, im->h);
    f = fopen(path, "wb");
    if (!f) {
        eb_img_free(im);
        return 1;
    }
    fwrite(im->px, 4, (size_t)im->w * (size_t)im->h, f);
    fclose(f);
    eb_img_free(im);
    return 0;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    int bad = 0, i;
    eb_layer vol[2] = {{10.0, 154, 154, 154}, {8.4, 242, 242, 242}};
    eb_layer knob[2] = {{11.0, 240, 150, 140}, {8.0, 229, 101, 87}};
    char name[64];
    int sizes[][2] = {{166, 5}, {420, 6}, {8, 5}, {37, 5}, {61, 6}};
    for (i = 0; i < 5; i++) {
        snprintf(name, sizeof name, "pill%d", i);
        bad |= dump(dir, name, eb_gfx_pill(sizes[i][0], sizes[i][1], 79, 79, 79));
    }
    bad |= dump(dir, "sqvol", eb_gfx_squircles(20, vol, 2));
    bad |= dump(dir, "sqbtn", eb_gfx_squircles(36, vol, 2));
    bad |= dump(dir, "sqbadge", eb_gfx_squircles(24, knob, 2));
    bad |= dump(dir, "discknob", eb_gfx_discs(22, knob, 2));
    bad |= dump(dir, "trash13", eb_gfx_trash(13, 157, 157, 157));
    bad |= dump(dir, "trash16", eb_gfx_trash(16, 157, 157, 157));
    {
        static const uint8_t line[3] = {74, 74, 74}, top[3] = {58, 58, 58}, body[3] = {43, 43, 43}, acc[3] = {96, 205, 255};
        static const uint8_t col[3] = {154, 98, 50}, chipc[3] = {47, 47, 47};
        static const uint8_t rb[10][3] = {{229,101,87},{224,168,85},{199,210,80},{140,208,90},{90,210,120},{90,210,190},{90,200,220},{90,150,230},{110,100,230},{180,100,230}};
        eb_chip_pal pal;
        const char *kinds[] = {"play", "stop", "pause", "reset", "down", "up", "wave", "tune", "mini", "gear", "power", "back", "chev_r", "chev_d", "check"};
        int ds[] = {13, 16, 22, 27};
        int j;
        memcpy(pal.chip, chipc, 3); memcpy(pal.line, line, 3); memcpy(pal.acc, acc, 3);
        bad |= dump(dir, "frame0", eb_gfx_frame(812, 238, 16, 1, line, top, body, 0));
        bad |= dump(dir, "frame1", eb_gfx_frame(780, 190, 18, 1, line, top, body, 40));
        bad |= dump(dir, "frame2", eb_gfx_frame(193, 54, 12, 1, line, top, body, 0));
        bad |= dump(dir, "frame3", eb_gfx_frame(380, 300, 16, 2, acc, top, body, 42));
        bad |= dump(dir, "chip0", eb_gfx_chip(62, 28, 12, 1.4, 0, col, NULL, &pal));
        bad |= dump(dir, "chip1", eb_gfx_chip(70, 28, 12, 1.4, 1, col, NULL, &pal));
        bad |= dump(dir, "chip2", eb_gfx_chip(80, 28, 12, 1.4, 0, NULL, rb, &pal));
        bad |= dump(dir, "chip3", eb_gfx_chip(53, 28, 12, 1.4, 0, NULL, NULL, &pal));
        bad |= dump(dir, "chip4", eb_gfx_chip(44, 28, 12, 1.4, 1, NULL, NULL, &pal));
        for (i = 0; i < 15; i++) {
            for (j = 0; j < 4; j++) {
                snprintf(name, sizeof name, "icon_%s_%d", kinds[i], ds[j]);
                bad |= dump(dir, name, eb_gfx_icon(kinds[i], ds[j], 255, 255, 255));
            }
        }
        bad |= dump(dir, "lcd0", eb_gfx_lcd("01:00:00", 34, acc, line));
        bad |= dump(dir, "lcd1", eb_gfx_lcd("00:29:55", 34, col, line));
        bad |= dump(dir, "lcd2", eb_gfx_lcd("12:34:56:78:9", 20, acc, line));
        bad |= dump(dir, "squash_vol", eb_gfx_squash(20, vol, 2, 4.0, 1.0));
        bad |= dump(dir, "squash_vol5", eb_gfx_squash(20, vol, 2, 4.0, 0.5));
        bad |= dump(dir, "squash_band", eb_gfx_squash(22, knob, 2, 2.0, 1.0));
        bad |= dump(dir, "squash_band3", eb_gfx_squash(22, knob, 2, 2.0, 0.3));
    }
    return bad;
}
