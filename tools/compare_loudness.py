# SPDX-License-Identifier: GPL-3.0-or-later
# Settled level of every preset in the Python Engine against the C numbers printed by build/test_loudness (A-weighted and flat, dB).
# Usage: python3 -I tools/compare_loudness.py <volume> <file with the output of build/test_loudness <volume>>
import sys, re, subprocess
import numpy as np
sys.path.insert(0, '/srv/hermes-work/projects/earbear-noise')
import earbear as E
vol = float(sys.argv[1])
FS = 44100
def aw(f):
    f2 = f * f
    ra = 12194.0**2 * f2 * f2 / ((f2 + 20.6**2) * np.sqrt((f2 + 107.7**2) * (f2 + 737.9**2)) * (f2 + 12194.0**2))
    return ra * ra * 10**0.2
def levels(x):
    n = 2048; w = np.hanning(n); f = np.arange(n // 2 + 1) * FS / n; a = aw(np.maximum(f, 1.0)); a[0] = 0
    A = []
    for i in range(0, len(x) - n, n):
        s = np.fft.rfft(x[i:i + n] * w)
        A.append((np.abs(s[1:n // 2])**2 * a[1:n // 2]).sum() / (n * n * 0.375 / 2))
    return 10 * np.log10(np.mean(A)), 10 * np.log10(np.mean(x.astype(np.float64)**2))
names = ['Brown','Pink','White','Grey','Infra','Ultra','Voice mask','Sea','Rain','Train','Airplane','Fireplace','Heartbeat']
res = {}
for nm in names:
    e = E.Engine(FS)
    if nm in E.SCENES:
        sc = E.SCENES[nm]; db = sc['db']
        e.sw = dict(E.DEF_SW, **sc.get('sw', {})); e.rh = dict(E.DEF_RH, **sc.get('rh', {})); e.bin = dict(E.DEF_BIN)
    else:
        db = E.PRESETS[nm]; e.sw, e.rh, e.bin = dict(E.DEF_SW), dict(E.DEF_RH), dict(E.DEF_BIN)
    e.target = E.dbv(db); e.cur[:] = e.target
    e.vol, e.width, e.tape, e.playing, e.fade_on = vol, 1.0, 0.0, True, False
    e.trim = min(10.0, np.sqrt(e.ref / max(e.power(E.dbv(db)), 1e-9)))
    e.mcur = E.RMS_MAX * vol**2 * e.trim
    out = []
    for b in range(260):
        e.fifo.clear(); e.produce_step(); out.append(e.fifo.popleft()[:, 0])
    res[nm] = levels(np.concatenate(out[80:]))
c = {}
for l in open(sys.argv[2]):
    m = re.match(r'(\S.*?)\s+off: flat\s+(-?[\d.]+) A\s+(-?[\d.]+)\s+on: flat\s+(-?[\d.]+) A\s+(-?[\d.]+)', l)
    if m: c[m.group(1)] = tuple(map(float, m.groups()[1:]))
print('vol %.2f      Python (A, flat)   C b4 (A, flat)   difference C-Py (A, flat)' % vol)
for nm in names:
    pa, pf = res[nm]; ca, cf = c[nm][3], c[nm][2]
    print('%-11s  %6.1f %6.1f      %6.1f %6.1f        %+5.1f  %+5.1f' % (nm, pa, pf, ca, cf, ca - pa, cf - pf))
