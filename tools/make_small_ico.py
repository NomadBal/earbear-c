#!/usr/bin/env python3
"""Writes res/earbear-small.ico from assets/earbear.ico: the same PNG images, only the sizes up to 64 px (the 128 and 256 px ones cost 43 KB
of the exe and only show in Explorer's "extra large icons" view). assets/earbear.ico stays the full-size icon for GitHub and for the logo.
Usage: python3 -I tools/make_small_ico.py   (run from the repository root; standard library only)"""
import struct

MAX = 64
d = open('assets/earbear.ico', 'rb').read()
n = struct.unpack('<H', d[4:6])[0]
keep = []
for i in range(n):
    w, h, c, r, pl, bpp, size, off = struct.unpack('<BBBBHHII', d[6 + 16 * i:22 + 16 * i])
    if (w or 256) <= MAX:
        keep.append((w, h, c, r, pl, bpp, d[off:off + size]))
out = struct.pack('<HHH', 0, 1, len(keep))
off = 6 + 16 * len(keep)
for w, h, c, r, pl, bpp, png in keep:
    out += struct.pack('<BBBBHHII', w, h, c, r, pl, bpp, len(png), off)
    off += len(png)
for k in keep:
    out += k[6]
open('res/earbear-small.ico', 'wb').write(out)
print('res/earbear-small.ico:', len(keep), 'sizes,', len(out), 'bytes (full icon', len(d), ')')
