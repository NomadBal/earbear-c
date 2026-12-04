# SPDX-License-Identifier: GPL-3.0-or-later
"""Same scenario as tools/switch_dump.c on the Python Engine (earbear.py): Brown playing, then the Rain scene. Prints peak and rms per block
side by side, so a spike at the switch shows up in one column and not in the other.
Usage: python3 -I tools/check_switch.py <folder of earbear.py> <switch_dump output file> [vol]"""
import sys, time
import numpy as np
sys.path.insert(0, sys.argv[1])
import earbear as E
vol = float(sys.argv[3]) if len(sys.argv) > 3 else 0.35
c = [tuple(map(float, l.split())) for l in open(sys.argv[2])]
e = E.Engine(44100)
def trim(db): return min(10.0, np.sqrt(e.ref / max(e.power(E.dbv(db)), 1e-9)))
pink = [-6.0 * i for i in range(10)]
rain = E.SCENES['Rain']['db']
e.target = E.dbv(pink); e.cur[:] = e.target
e.vol, e.width, e.tape, e.playing, e.fade_on = vol, 1.0, 0.0, True, True
e.bin, e.sw, e.rh = dict(E.DEF_BIN), dict(E.DEF_SW), dict(E.DEF_RH)
e.trim = trim(pink)
rows = []
for b in range(160):
    if b == 120:
        e.target = E.dbv(rain); e.trim = trim(rain); e.slew_until = time.monotonic() + 1e9
        e.rh = dict(E.DEF_RH, **E.SCENES['Rain']['rh'])
    if b == 155: e.slew_until = 0
    e.fifo.clear(); e.produce_step()
    blk = e.fifo.popleft()
    rows.append((float(np.abs(blk).max()), float(np.sqrt((blk.astype(np.float64) ** 2).mean()))))
print('block   C peak   C rms   |  Py peak  Py rms')
for b in list(range(116, 160, 2)):
    print('%4d  %7.4f %7.4f  | %7.4f %7.4f' % (b, c[b][1], c[b][2], rows[b][0], rows[b][1]))
cp = max(r[1] for r in c[120:]); pp = max(r[0] for r in rows[120:])
cr = max(r[2] for r in c[120:]); pr = max(r[1] for r in rows[120:])
print('after switch: max peak C %.4f Py %.4f; max rms C %.4f Py %.4f' % (cp, pp, cr, pr))
