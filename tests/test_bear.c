/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests of src/bear.c (easter egg) and the ripple shape of src/gfx.c. */
#include <stdio.h>
#include <string.h>
#include "../src/bear.h"
#include "../src/gfx.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    static unsigned char a[64 * 64 * 4], b[64 * 64 * 4], c[64 * 64 * 4];
    int x, mid_diff = 0;
    const unsigned char col[3] = {96, 205, 255};
    eb_img *r;
    CHECK(eb_bear_frame(a, 8, 0) == 1 && eb_bear_frame(a, 1000, 0) == 1 && eb_bear_frame(NULL, 64, 0) == 1, "bad sizes refused");
    CHECK(eb_bear_frame(a, 64, 0.0) == 0 && eb_bear_frame(b, 64, EB_EGG_SECS) == 0 && eb_bear_frame(c, 64, 1.3) == 0, "frames");
    CHECK(!memcmp(a, b, sizeof a), "both ends of the animation are the plain logo");
    for (x = 0; x < (int)sizeof a; x++) mid_diff += a[x] != c[x];
    CHECK(mid_diff > 300, "the middle of the animation differs from the plain logo (%d bytes)", mid_diff);
    CHECK(a[3] == 0 && a[(32 * 64 + 32) * 4 + 3] == 255, "corner transparent, centre opaque");
    CHECK(eb_bear_frame(a, 64, -5.0) == 0 && eb_bear_frame(a, 64, 99.0) == 0, "t outside the range is clamped");
    r = eb_gfx_ripple(40, 28, 3, 1.2, col, 0.38, 10);
    CHECK(r && r->w == 46 && r->h == 34, "ripple size");
    if (r) {
        CHECK(r->px[(17 * 46 + 23) * 4 + 3] == 0, "inside of the ripple is empty");
        CHECK(r->px[(17 * 46 + 0) * 4 + 3] > 0 && r->px[(17 * 46 + 0) * 4 + 3] <= 97, "edge of the ripple has at most the given opacity");
        eb_img_free(r);
    }
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
