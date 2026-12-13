"""The copper's Wire Tension range as the engine plays it (Drum::setWireRange; Kris, 2026-12-13, sweep B):
t 0 = tight 1 (the tightest), the wires-on model as fitted where it falls (s 0.5), t 1 = nearly wires off.
Per slot and noise band, three anchors (log values), a monotone cubic (PCHIP, as scipy's) through them at s 0, 0.5, 1:
 slot decay rate:  A x 1.12 under 600 Hz | B as fitted | C under 1.5 kHz: x (off / on)^(1 - 0.075)
 band level:       A 2 dB down under 1 kHz | B as fitted | C where the wires add to the wires-off band:
                   sqrt(off^2 + w (on^2 - off^2)), w = 10^(-14/10); elsewhere as fitted
 band decay rate:  A x (1 + k), k 0.8 under 1 kHz, 0.5 to 4 kHz, 0.35 above | B as fitted |
                   C (where the wires add) exp(w ln on + (1 - w) ln(off x 1.15)): the wire sustain (/ 1.15) as the rest
The wire sustain divides every band's decay rate by 1.15 after (as the engine's wireSus_). t -> s: TABLE."""
import json, copy, numpy as np
from scipy.interpolate import PchipInterpolator
SUS = 1.15; LOOSE_DB = 14.0; KEPT1 = 0.075; TIGHT_DB = 2.0; TIGHT_K = (0.8, 0.5, 0.35); BODY_TIGHT = 1.12
def kband(fc): return TIGHT_K[0] if fc < 1000 else TIGHT_K[1] if fc < 4000 else TIGHT_K[2]
def pchip3(v, s): return float(PchipInterpolator([0, 0.5, 1], v)(s))
def at_s(on, off, s):
    M = copy.deepcopy(on); w = 10 ** (-LOOSE_DB / 10)
    for art, A in M['articulations'].items():
        for i, L in enumerate(A['layers']):
            Lf = off['articulations'][art]['layers'][i]
            f = np.array(L['freq']); d = np.array(L['decay']); df = np.array(Lf['decay'])
            la = np.where(f < 600, np.log(BODY_TIGHT), 0.0); lc = np.where(f < 1500, (1 - KEPT1) * np.log(df / d), 0.0)
            m = PchipInterpolator([0, 0.5, 1], np.vstack([la, np.zeros_like(la), lc]), axis=0)(s)
            L['decay'] = (d * np.exp(m)).tolist()
            for b, bf in zip(L['noise'], Lf['noise']):
                fc = np.sqrt(b['lo'] * b['hi']); pk, nd, pf, ndf = b['peak_rms'], b['decay'], bf['peak_rms'], bf['decay']
                lpA = np.log(pk + 1e-12) - (TIGHT_DB / 20 * np.log(10) if fc < 1000 else 0); ldA = np.log(nd * (1 + kband(fc)))
                if pk > pf:
                    lpC = 0.5 * np.log(pf ** 2 + w * (pk ** 2 - pf ** 2)); ldC = w * np.log(nd) + (1 - w) * np.log(ndf * SUS)
                else:
                    lpC, ldC = np.log(pk + 1e-12), np.log(nd)
                b['peak_rms'] = float(np.exp(pchip3([lpA, np.log(pk + 1e-12), lpC], s)))
                b['decay'] = float(np.exp(pchip3([ldA, np.log(nd), ldC], s))) / SUS
    return M
TABLE = None
def model(on, off, t):
    s = float(np.interp(t, TABLE['t'], TABLE['s'])) if TABLE else t
    return at_s(on, off, s)
