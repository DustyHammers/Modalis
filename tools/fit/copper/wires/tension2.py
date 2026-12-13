"""Wire Tension, one smooth range (Kris, 2026-12-13): t = 0 tight 1 (tightest), t = 1 nearly wires off; the current
wires-on model wherever it falls. Three anchors: A = tight 1 (tension.tighten x = 1), B = the current model (wire
sustain 1.15, as the plugin plays it), C = nearly off (each noise band: the wires-off band plus the wires' excess
LOOSE_DB down, ringing x 1/(1 - LOOSE_DEC) longer; the body's slots under 1.5 kHz keep kept(1) of the wires' damping).
Every number (each band's log level, log decay and peak time; each slot's log decay) runs a monotone cubic (PCHIP)
through A, B, C over a path s (A 0, B 0.5, C 1); then t is s re-spaced by the sound's change (band levels in time
windows of rendered hits), so equal knob steps are equal steps in sound. pathfile: the t -> s table."""
import json, copy, numpy as np
from scipy.interpolate import PchipInterpolator
import tension as T
LOOSE_DB = 14.0; LOOSE_DEC = 0.3
def anchor_C(on, off):
    M = copy.deepcopy(on); w = 10 ** (-LOOSE_DB / 10)
    for art, A in M['articulations'].items():
        for i, L in enumerate(A['layers']):
            Lf = off['articulations'][art]['layers'][i]
            for b, bf in zip(L['noise'], Lf['noise']):
                Pon, Pof = b['peak_rms'] ** 2, bf['peak_rms'] ** 2
                if Pon <= Pof: b['decay'] /= 1.15; continue
                P = Pof + w * (Pon - Pof)
                b['peak_rms'] = float(np.sqrt(max(P, 1e-30)))
                b['decay'] = float(np.exp(w * np.log(b['decay'] / 1.15 * (1 - LOOSE_DEC)) + (1 - w) * np.log(bf['decay'])))
                b['t_peak'] = w * b['t_peak'] + (1 - w) * bf['t_peak']
            f = np.array(L['freq']); d = np.array(L['decay']); df = np.array(Lf['decay']); m = f < 1500
            d[m] = df[m] * (d[m] / df[m]) ** T.kept(1.0); L['decay'] = d.tolist()
    return M
def anchor_B(on):
    M = copy.deepcopy(on)
    for A in M['articulations'].values():
        for L in A['layers']:
            for b in L['noise']: b['decay'] /= 1.15
    return M
def anchor_L(on, off):
    """loose, the wires still on: their excess over the wires-off band 4 dB down above 4 kHz, 1 dB up at 1-4 kHz, ringing
    x 1.7 longer, peaking x 1.6 later; the body keeps kept(0.5) of their damping"""
    M = copy.deepcopy(on)
    for art, A in M['articulations'].items():
        for i, L in enumerate(A['layers']):
            Lf = off['articulations'][art]['layers'][i]
            for b, bf in zip(L['noise'], Lf['noise']):
                fc = np.sqrt(b['lo'] * b['hi']); Pon, Pof = b['peak_rms'] ** 2, bf['peak_rms'] ** 2
                if Pon <= Pof: b['decay'] /= 1.15; continue
                gdb = -2.0 if fc >= 4000 else 2.0 if fc >= 1000 else 0.0
                ex = (Pon - Pof) * 10 ** (gdb / 10); sw = ex / (ex + Pof)
                b['peak_rms'] = float(np.sqrt(Pof + ex))
                b['decay'] = float(np.exp(sw * np.log(b['decay'] / 1.15 / 2.5) + (1 - sw) * np.log(b['decay'] / 1.15)))
                b['t_peak'] = b['t_peak'] * (1 + 1.0 * sw)
            f = np.array(L['freq']); d = np.array(L['decay']); df = np.array(Lf['decay']); m = f < 1500
            d[m] = df[m] * (d[m] / df[m]) ** T.kept(0.6); L['decay'] = d.tolist()
    return M
def anchors(on, off): return T.tighten(copy.deepcopy(on), 1.0), anchor_B(on), anchor_L(on, off), anchor_C(on, off)
SPOS = [0.0, 1 / 3, 2 / 3, 1.0]
def at_s(As, s):
    """the model at path position s (0 A, 0.5 B, 1 C)"""
    M = copy.deepcopy(As[1]); S = SPOS
    pc = lambda *v: float(PchipInterpolator(S, list(v))(s))
    for art in M['articulations']:
        for i, L in enumerate(M['articulations'][art]['layers']):
            Ls = [X['articulations'][art]['layers'][i] for X in As]
            for k, b in enumerate(L['noise']):
                bs = [x['noise'][k] for x in Ls]
                b['peak_rms'] = float(np.exp(pc(*(np.log(x['peak_rms'] + 1e-30) for x in bs))))
                b['decay'] = float(np.exp(pc(*(np.log(x['decay']) for x in bs))))
                b['t_peak'] = pc(*(x['t_peak'] for x in bs))
            L['decay'] = np.exp(PchipInterpolator(S, np.vstack([np.log(np.array(x['decay'])) for x in Ls]), axis=0)(s)).tolist()
    return M
def model(As, path, t):
    ts, ss = path; return at_s(As, float(np.interp(t, ts, ss)))
