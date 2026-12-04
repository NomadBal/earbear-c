/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Writes frames of the easter egg as PPM files on a grey background, for a look and for comparison with bear_frame of earbear.py.
 * Usage: bear_dump <folder> <size>   (writes bear_<n>.ppm for t = 0, 0.65, 1.3, 1.9, 2.6) */
#include <stdio.h>
#include <stdlib.h>
#include "../src/bear.h"

int main(int argc, char **argv)
{
    static const double T[5] = {0, 0.65, 1.3, 1.9, 2.6};
    int size = argc > 2 ? atoi(argv[2]) : 64, n, i;
    unsigned char *px = (unsigned char *)malloc((size_t)size * size * 4);
    for (n = 0; n < 5; n++) {
        char path[512];
        FILE *f;
        if (eb_bear_frame(px, size, T[n]))
            return 1;
        snprintf(path, sizeof path, "%s/bear_%d.ppm", argv[1], n);
        f = fopen(path, "wb");
        fprintf(f, "P6\n%d %d\n255\n", size, size);
        for (i = 0; i < size * size; i++) {
            unsigned a = px[4 * i + 3];
            unsigned char c[3];
            int k;
            for (k = 0; k < 3; k++) c[k] = (unsigned char)((px[4 * i + k] * a + 32 * (255 - a)) / 255);
            fwrite(c, 1, 3, f);
        }
        fclose(f);
    }
    free(px);
    return 0;
}
