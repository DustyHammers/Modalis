"""Wire Tension t (0 tight .. 1 loose) on the copper's medium models, the new range (Kris, 2026-12-13):
 t = 0: tight 1 (tighten.py x = 1); t = 0.5: the current wires-on model (as in the plugin, wire sustain 1.15);
 t = 1: nearly wires off.
Tight half (t < 0.5): tighten.py with x = (0.5 - t) / 0.5.
Loose half, u = (t - 0.5) / 0.5: each noise band is the wires-off model's band plus the wires' excess over it; the
excess LOOSE_DB x u^1.5 dB down and its decay rates x (1 - LOOSE_DEC u) (loose wires ring a little longer); the body's slots under 1.5 kHz keep wireDampingKept(u) of the wires' damping
(their decay rate between the wires-off model's and the wires-on model's, in log)."""
import json, copy, numpy as np, subprocess, sys
LOOSE_DB = 14.0; LOOSE_DEC = 0.3
KEPT = [1.0, 0.605, 0.366, 0.196, 0.075]
def kept(u):
    x = min(max(u, 0), 1) * 4; i = min(3, int(x)); return KEPT[i] + (KEPT[i + 1] - KEPT[i]) * (x - i)
def tighten(M, x):
    for A in M['articulations'].values():
        for L in A['layers']:
            for b in L['noise']:
                fc = np.sqrt(b['lo'] * b['hi']); k = 0.8 if fc < 1000 else 0.5 if fc < 4000 else 0.35
                b['decay'] = b['decay'] / 1.15 * (1 + k * x); b['t_peak'] = b['t_peak'] / (1 + 0.5 * x)
                if fc < 1000: b['peak_rms'] *= 10 ** (-2 * x / 20)
            f = np.array(L['freq']); d = np.array(L['decay']); d[f < 600] *= 1 + 0.12 * x; L['decay'] = d.tolist()
    return M
def model(on, off, t):
    M = copy.deepcopy(on)
    if t <= 0.5: return tighten(M, (0.5 - t) / 0.5)
    u = (t - 0.5) / 0.5; kp = kept(u); w = 10 ** (-LOOSE_DB * u ** 1.5 / 10)
    for art, A in M['articulations'].items():
        for i, L in enumerate(A['layers']):
            Lf = off['articulations'][art]['layers'][i]
            for b, bf in zip(L['noise'], Lf['noise']):
                # the band = the wires-off drum's own noise + the wires' excess; only the excess backs off (w), and
                # loose wires ring a little longer (x (1 - LOOSE_DEC u) on their decay rate)
                Pon, Pof = b['peak_rms'] ** 2, bf['peak_rms'] ** 2; ex = w * max(Pon - Pof, 0.0)
                don = b['decay'] / 1.15 * (1 - LOOSE_DEC * u); dof = bf['decay']
                sw = ex / (ex + Pof + 1e-30)
                b['peak_rms'] = float(np.sqrt(Pof + ex))
                b['decay'] = float(np.exp(sw * np.log(don) + (1 - sw) * np.log(dof)))
                b['t_peak'] = sw * b['t_peak'] + (1 - sw) * bf['t_peak']
            f = np.array(L['freq']); d = np.array(L['decay']); df = np.array(Lf['decay']); m = f < 1500
            d[m] = df[m] * (d[m] / df[m]) ** kp; L['decay'] = d.tolist()
    return M
