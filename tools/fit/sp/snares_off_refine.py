"""Refine a derived snares-off model's body (snares_off.py): per articulation and velocity layer, the
decay slope (dB/s, 30-700 ms) of each octave band centred on f_main * 2^k (k = -1 .. 2) must change
from the target's wires-on model by the same ratio as from Snare 1 (on) to Snare 2 (off) in the band
at the same place relative to their main modes. Slot decays in the band are scaled to get there
(3 passes). Wire bands (above 4 x f_main) are left as snares_off.py set them."""
import sys, json, math
import numpy as np
sys.path.insert(0, '/home/claude/tympanis/prototype'); sys.path.insert(0, '/home/claude/work')
import engine as E
from snares_off import M, ON, OFF, FMAIN
SR = E.SR
KS = (-1, 0, 1, 2)

def render(model, vel, art, dur=0.9):
    d = E.ModalDrum(model, variation=False)
    d.strike(vel, art)
    return d.render(int(dur * SR))

def slopes(y, fm):
    fr = int(0.02 * SR); n = len(y) // fr
    S = np.abs(np.fft.rfft(y[:n * fr].reshape(n, fr) * np.hanning(fr), axis=1)) ** 2
    f = np.fft.rfftfreq(fr, 1 / SR); t = (np.arange(n) + 0.5) * 0.02
    out = []
    for k in KS:
        c = fm * 2 ** k; m = (f >= c / 1.414) & (f < c * 1.414)
        e = 10 * np.log10(S[:, m].sum(1) + 1e-20)
        sel = (t >= 0.03) & (t <= 0.7) & (e > e.max() - 40)
        out.append(np.polyfit(t[sel], e[sel], 1)[0] if sel.sum() >= 4 else float('nan'))
    return np.array(out)

def refine(derived_path, target_on, passes=3):
    mod = json.load(open(derived_path))
    fon, foff, ftg = FMAIN[ON], FMAIN[OFF], FMAIN[target_on]
    for art, A in mod['articulations'].items():
        L = A['layers']; n = len(L)
        for i in range(n):
            vel = 1 - i / max(1, n - 1)
            want = slopes(render(M + target_on + '.json', vel, art), ftg) * \
                   slopes(render(M + OFF + '.json', vel, art), foff) / slopes(render(M + ON + '.json', vel, art), fon)
            for p in range(passes):
                json.dump(mod, open(derived_path, 'w'))
                got = slopes(render(derived_path, vel, art), ftg)
                F = np.array(L[i]['freq']); D = np.array(L[i]['decay'])
                for j, k in enumerate(KS):
                    if not (np.isfinite(want[j]) and np.isfinite(got[j])) or got[j] >= 0: continue
                    r = float(np.clip(want[j] / got[j], 0.5, 2.0))
                    c = ftg * 2 ** k; m = (F >= c / 1.414) & (F < c * 1.414)
                    D[m] *= r
                L[i]['decay'] = [float(x) for x in D]
            print('%s layer %d: want %s dB/s, got %s' % (art, i + 1, np.round(want, 0), np.round(got, 0)), flush=True)
    json.dump(mod, open(derived_path, 'w'))

if __name__ == '__main__':
    refine(sys.argv[1], sys.argv[2])
