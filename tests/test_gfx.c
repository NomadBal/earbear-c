/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include "check.h"
#include "../src/gfx.h"

static uint8_t alpha_at(const eb_img *im, int x, int y) { return im->px[((size_t)y * im->w + x) * 4 + 3]; }

void test_gfx(void)
{
    eb_layer two[2] = {{10.0, 154, 154, 154}, {8.4, 242, 242, 242}};
    eb_img *im;
    int x, y;

    /* pill: size, symmetry, solid middle, transparent corner */
    im = eb_gfx_pill(166, 5, 79, 79, 79);
    CHECK(im && im->w == 5 && im->h == 166);
    if (im) {
        CHECK(alpha_at(im, 2, 83) == 255);
        CHECK(alpha_at(im, 0, 0) < 255);
        for (y = 0; y < im->h; y++)
            for (x = 0; x < im->w; x++)
                CHECK(alpha_at(im, x, y) == alpha_at(im, im->w - 1 - x, im->h - 1 - y));
    }
    eb_img_free(im);

    /* squircle with two layers: centre takes the inner colour, outside stays transparent */
    im = eb_gfx_squircles(20, two, 2);
    CHECK(im && im->w == 20 && im->h == 20);
    if (im) {
        CHECK(alpha_at(im, 0, 0) == 0);
        CHECK(alpha_at(im, 10, 10) == 255);
        CHECK(im->px[(10 * 20 + 10) * 4] == 242);
    }
    eb_img_free(im);

    /* disc is round: the diagonal corner is empty where the squircle still has coverage */
    im = eb_gfx_discs(22, two, 1);
    CHECK(im && alpha_at(im, 1, 1) == 0 && alpha_at(im, 11, 11) == 255);
    eb_img_free(im);

    im = eb_gfx_trash(13, 157, 157, 157);
    CHECK(im && im->w == 13 && im->h == 13);
    eb_img_free(im);

    /* bad input must fail cleanly, never crash */
    CHECK(eb_gfx_pill(0, 5, 0, 0, 0) == NULL);
    CHECK(eb_gfx_pill(5, -1, 0, 0, 0) == NULL);
    CHECK(eb_gfx_pill(100000, 5, 0, 0, 0) == NULL);
    CHECK(eb_gfx_squircles(10, NULL, 2) == NULL);
    CHECK(eb_gfx_discs(-4, two, 2) == NULL);
    eb_img_free(NULL);
}

int eb_checks, eb_failures;

int main(void)
{
    test_gfx();
    printf("%d checks, %d failures\n", eb_checks, eb_failures);
    return eb_failures ? 1 : 0;
}
