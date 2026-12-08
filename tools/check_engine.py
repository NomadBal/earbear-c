# SPDX-License-Identifier: GPL-3.0-or-later
"""Compares sounds rendered by tools/engine_dump.c with the Python Engine of earbear.py: overall level per channel, level in
1/3-octave bands (Welch average) and stereo correlation. The noise is random, so the two renders are never equal: the
statistics have to agree. Usage: python3 -I tools/check_engine.py <folder with the .f32 files> <folder of earbear.py>"""
import sys

import numpy as np

dumps, repo = sys.argv[1], sys.argv[2]
sys.path.insert(0, repo)
import earbear as E   # noqa: E402

M = E.MIN
CASES = {
    'pink': ([0, -3, -6, -9, -12, -15, -18, -21, -24, -27], 0.0, 1.0, E.DEF_BIN, E.DEF_SW, E.DEF_RH),
    'brown_tape': ([0, -6, -12, -18, -24, -30, -36, -42, -48, -54], 0.3, 0.4, E.DEF_BIN, E.DEF_SW, E.DEF_RH),
    'infra_mono': ([0, -4, -14, -40, M, M, M, M, M, M], 0.0, 0.0, E.DEF_BIN, E.DEF_SW, E.DEF_RH),
    'binaural': ([-30] * 10, 0.0, 1.0, dict(E.DEF_BIN, on=True, level=E.DEF_BIN['level'] + 6.0), E.DEF_SW, E.DEF_RH),   # +6 dB: the C engine's deliberate binaural gain (decision 28)
    'swell': (E.SCENES['Sea']['db'], 0.0, 1.0, E.DEF_BIN, E.SCENES['Sea']['sw'], E.DEF_RH),
    'drops': (E.SCENES['Rain']['db'], 0.0, 1.0, E.DEF_BIN, E.DEF_SW, E.SCENES['Rain']['rh']),
    'crackle': (E.SCENES['Fireplace']['db'], 0.0, 1.0, E.DEF_BIN, E.SCENES['Fireplace']['sw'], E.SCENES['Fireplace']['rh']),
    'train': (E.SCENES['Train']['db'], 0.0, 1.0, E.DEF_BIN, E.SCENES['Train']['sw'], E.SCENES['Train']['rh']),
    'heartbeat': (E.SCENES['Heartbeat']['db'], 0.0, 1.0, E.DEF_BIN, E.DEF_SW, E.SCENES['Heartbeat']['rh']),
}
FS, H = 44100, E.H


def render_python(db, tape, width, b, sw, rh, blocks=200):
    e = E.Engine(FS)
    e.cur[:] = E.dbv(db)
    e.bin, e.sw, e.rh = dict(b), dict(sw), dict(rh)
    e.trim = min(10.0, np.sqrt(e.ref / max(e.power(E.dbv(db)), 1e-9)))
    gain = 0.1 * e.trim
    out = []
    for n in range(blocks):
        out.append(np.tanh(e.safe(e.hop(e.cur, tape, width) * gain, 0.1)))
    return np.concatenate(out).astype(np.float32)


def third_octave(x):
    """Mean power spectrum (Hann, 4096) summed in 1/3-octave bands, in dB."""
    n = 4096
    w = np.hanning(n)
    acc = np.zeros(n // 2 + 1)
    cnt = 0
    for i in range(0, len(x) - n, n // 2):
        acc += np.abs(np.fft.rfft(x[i:i + n] * w)) ** 2
        cnt += 1
    acc /= cnt
    f = np.arange(n // 2 + 1) * FS / n
    centres = 1000 * 2 ** (np.arange(-14, 12) / 3)
    out = []
    for c in centres:
        m = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        out.append(10 * np.log10(acc[m].sum() + 1e-20) if m.any() else np.nan)
    return centres, np.array(out)


bad = 0
for name, (db, tape, width, b, sw, rh) in CASES.items():
    c = np.fromfile('%s/%s.f32' % (dumps, name), np.float32).reshape(-1, 2)
    py = render_python(db, tape, width, b, sw, rh)
    rms = lambda x: 20 * np.log10(np.sqrt((x.astype(np.float64) ** 2).mean(axis=0)) + 1e-20)
    corr = lambda x: float(np.corrcoef(x[:, 0], x[:, 1])[0, 1])
    fc, sc = third_octave(c[:, 0])
    _, sp = third_octave(py[:, 0])
    ok = ~np.isnan(sc) & ~np.isnan(sp) & (sp > sp.max() - 50)
    dev = np.abs(sc[ok] - sp[ok])
    d_rms = np.abs(rms(c) - rms(py)).max()
    d_corr = abs(corr(c) - corr(py))
    print('%-11s rms C %s Py %s dB (max diff %.2f)  stereo corr C %.3f Py %.3f  spectrum: mean dev %.2f dB, max %.2f dB over %d bands'
          % (name, np.round(rms(c), 2), np.round(rms(py), 2), d_rms, corr(c), corr(py), dev.mean(), dev.max(), ok.sum()))
    tol_rms = 1.5 if name in ('drops', 'crackle', 'train', 'heartbeat', 'swell') else 0.6
    if d_rms > tol_rms or d_corr > 0.08 or dev.mean() > 1.0:
        bad += 1
        print('   -> OUT OF TOLERANCE')
print('FAIL: %d case(s)' % bad if bad else 'OK: level, stereo and spectrum agree with the Python engine in every case')
sys.exit(1 if bad else 0)
