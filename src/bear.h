/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The easter egg: the logo bear puts its headphones on its real ears and winks. A port of bear_frame() of earbear.py: shapes on a
 * 1024 grid, drawn 4x oversampled, one white outline around the figure, orange disc behind. Pure code. */
#ifndef EB_BEAR_H
#define EB_BEAR_H

#define EB_EGG_SECS 2.6
#define EB_EGG_FRAMES 78

/* Draws the logo at time t (0 .. EB_EGG_SECS; both ends are the plain logo) into rgba, size x size, not premultiplied. 16 <= size <= 256.
 * Returns 0 on success, 1 on a bad size or no memory. */
int eb_bear_frame(unsigned char *rgba, int size, double t);

#endif
