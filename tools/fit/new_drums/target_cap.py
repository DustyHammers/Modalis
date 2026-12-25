"""The Snare's Wire Tension target with its long rings capped (Kris, 2026-12-23, variant V3: the head goes all the way to
the target as the wires loosen, and some of the target's tones rang far longer than the wires-off drum's, 1069 Hz 1.9 s
against 0.5 s: a bell as the wires loosened). No target tone rings longer than the wires-off drum's tones near it: each
slot's decay rate at least the median of the wires-off model's (same articulation and layer, its sounding slots) within a
sixth of an octave, else a third, else two thirds; none there: as it is. Used by snare_wires.py and tools/bake_kit.py."""
import copy
import numpy as np


def cap_target(tg, off):
    """tg, off: model dicts (the target, the wires-off model); returns the capped target (a copy)."""
    t = copy.deepcopy(tg)
    for art, A in t['articulations'].items():
        for i, l in enumerate(A['layers']):
            lo = off['articulations'][art]['layers'][i]
            fo, do, ao = np.array(lo['freq']), np.array(lo['decay']), np.array(lo['amp'])
            f, d = np.array(l['freq']), np.array(l['decay'], dtype=float)
            for k in range(len(f)):
                for w in (1 / 6, 1 / 3, 2 / 3):
                    m = (fo > f[k] * 2 ** -w) & (fo < f[k] * 2 ** w) & (ao > 0)
                    if m.sum() >= 1:
                        break
                if m.sum() == 0:
                    continue
                d[k] = max(d[k], float(np.median(do[m])))
            l['decay'] = d.tolist()
    return t


def fix_rim_top(tg):
    """The target's top rim layer as its third (Kris, 2026-12-24: fully loose at velocity 127 the rim shot "not rimshots"):
    its tones came out 6.6 dB over the wires-on model's top rim layer and 10 dB over the wires-off model's, its other
    layers in line with the wires-off model's; the wires-off model's own top rim layer is its third for the same reason
    (docs/FITTING.md). Tones and noise from layer 3; returns a copy."""
    t = copy.deepcopy(tg)
    L = t['articulations']['rim']['layers']
    for k in ('amp', 'decay', 'phase', 'noise', 'noise_r'):
        if k in L[2]: L[0][k] = copy.deepcopy(L[2][k])
    return t
