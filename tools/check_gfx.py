# SPDX-License-Identifier: GPL-3.0-or-later
"""Compares the raw shapes written by tools/gfx_dump.c with the numpy helpers of the Python EarBear.
Usage: python3 -I tools/check_gfx.py <folder with the .rgba files> <path of earbear.py's folder>   (needs numpy)"""
import glob
import os
import sys

import numpy as np

dumps, repo = sys.argv[1], sys.argv[2]
sys.path.insert(0, repo)
import earbear as E   # noqa: E402

CASES = {
    'pill0': lambda: E.pill_arr(166, 5, (79, 79, 79)), 'pill1': lambda: E.pill_arr(420, 6, (79, 79, 79)),
    'pill2': lambda: E.pill_arr(8, 5, (79, 79, 79)), 'pill3': lambda: E.pill_arr(37, 5, (79, 79, 79)),
    'pill4': lambda: E.pill_arr(61, 6, (79, 79, 79)),
    'sqvol': lambda: E.sq_arr(20, [(10.0, (154, 154, 154)), (8.4, (242, 242, 242))]),
    'sqbtn': lambda: E.sq_arr(36, [(10.0, (154, 154, 154)), (8.4, (242, 242, 242))]),
    'sqbadge': lambda: E.sq_arr(24, [(11.0, (240, 150, 140)), (8.0, (229, 101, 87))]),
    'discknob': lambda: E.disc_arr(22, [(11.0, (240, 150, 140)), (8.0, (229, 101, 87))]),
    'trash13': lambda: E.trash_arr(13, (157, 157, 157)), 'trash16': lambda: E.trash_arr(16, (157, 157, 157)),
}
L = (79, 79, 79)
LINE, TOP, BODY, ACC, COL, CHIPC = (74, 74, 74), (58, 58, 58), (43, 43, 43), (96, 205, 255), (154, 98, 50), (47, 47, 47)
PAL = dict(chip=CHIPC, line=LINE, acc=ACC)
RB = [(229, 101, 87), (224, 168, 85), (199, 210, 80), (140, 208, 90), (90, 210, 120), (90, 210, 190), (90, 200, 220), (90, 150, 230), (110, 100, 230), (180, 100, 230)]
VOL = [(10.0, (154, 154, 154)), (8.4, (242, 242, 242))]
KNOB = [(11.0, (240, 150, 140)), (8.0, (229, 101, 87))]
CASES.update({
    'frame0': lambda: E.frame_arr(812, 238, 16, 1, LINE, TOP, BODY, 0), 'frame1': lambda: E.frame_arr(780, 190, 18, 1, LINE, TOP, BODY, 40),
    'frame2': lambda: E.frame_arr(193, 54, 12, 1, LINE, TOP, BODY, 0), 'frame3': lambda: E.frame_arr(380, 300, 16, 2, ACC, TOP, BODY, 42),
    'chip0': lambda: E.chip_arr(62, 28, 12, 1.4, False, COL, False, PAL), 'chip1': lambda: E.chip_arr(70, 28, 12, 1.4, True, COL, False, PAL),
    'chip3': lambda: E.chip_arr(53, 28, 12, 1.4, False, None, False, PAL), 'chip4': lambda: E.chip_arr(44, 28, 12, 1.4, True, None, False, PAL),
    'lcd0': lambda: E.lcd_arr('01:00:00', 34, ACC, LINE), 'lcd1': lambda: E.lcd_arr('00:29:55', 34, COL, LINE),
    'lcd2': lambda: E.lcd_arr('12:34:56:78:9', 20, ACC, LINE),
    'squash_vol': lambda: E.squash_arr(20, VOL, 4, 1.0), 'squash_vol5': lambda: E.squash_arr(20, VOL, 4, 0.5),
    'squash_band': lambda: E.squash_arr(22, KNOB, 2, 1.0), 'squash_band3': lambda: E.squash_arr(22, KNOB, 2, 0.3),
})
for kind in ('play', 'stop', 'pause', 'reset', 'down', 'up', 'wave', 'tune', 'mini', 'gear', 'power', 'back', 'chev_r', 'chev_d', 'check'):
    for d in (13, 16, 22, 27):
        CASES['icon_%s_%d' % (kind, d)] = (lambda kind=kind, d=d: E.icon_arr(kind, d, (255, 255, 255)))
# rainbow chip: the Python helper reads the band colours from earbear.COLORS, so it is compared with that palette
E.COLORS[:] = ['#%02x%02x%02x' % c for c in RB]
CASES['chip2'] = lambda: E.chip_arr(80, 28, 12, 1.4, False, None, True, PAL)
bad = 0
for name, make in CASES.items():
    ref = make()
    f = glob.glob(os.path.join(dumps, name + '.*.rgba'))[0]
    got = np.frombuffer(open(f, 'rb').read(), np.uint8).reshape(ref.shape)
    d = np.abs(got.astype(int) - ref.astype(int))
    print('%-9s %-9s differing bytes %5d  max diff %d' % (name, 'x'.join(map(str, ref.shape[:2])), int((d > 0).sum()), d.max()))
    bad += int((d > 1).sum())
print('FAIL' if bad else 'OK: every byte equal or off by at most 1')
sys.exit(1 if bad else 0)
