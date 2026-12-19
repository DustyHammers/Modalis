#!/usr/bin/env python3
"""The roto-toms' pitch, version D (Kris, 2026-12-19, renders RotoTom_*in_A-current_B-glide2x_C-onepitch_D-overtones-6dB).

Applied once to the three roto-tom models (resources/models/TOM_950/951/952_*.json), every layer of the head and the
rim shot:
  1. glide x 2: each layer's tension glide (glide_g, and glide_g2 where there is one) doubled, so the bake's glide cap
     (1.3 x the hardest layer's) doubles with it;
  2. one pitch: the modes within +-W of the main note (the bake's f_main: the strongest mode under 600 Hz; W 6 % on the
     8" and 10", 14 % on the 12") take the strongest one's frequency and phase, their levels scaled by
     sqrt(sum a^2) / sum a, so the cluster rings as one note with its energy as before (it beat; the 12"'s tail slid to
     a lower mode);
  3. overtones -6 dB: every mode above 1.3 x the main note at half its level.
Run from the repo root: python3 tools/fit/roto_one_pitch.py  (then tools/bake_kit.py). Running it twice applies it twice.
"""
import json, os, sys
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MODELS = {  # model file, the bake's f_main (Hz) before this change, cluster width W
    'TOM_950_Roto_8tom.json': (343.3285381323886, 0.06),
    'TOM_951_Roto_10tom.json': (244.2543383564159, 0.06),
    'TOM_952_Roto_12tom.json': (187.2978327207137, 0.14),
}
GLIDE, OVER_FROM, OVER_GAIN = 2.0, 1.3, 0.5


def apply(path, f_main, w):
    d = json.load(open(path))
    for art in d['articulations'].values():
        for L in art['layers']:
            for g in ('glide_g', 'glide_g2'):
                if g in L:
                    L[g] = float(L[g]) * GLIDE
            f = np.array(L['freq'], float)
            a = np.array(L['amp'], float)
            ph = np.array(L['phase'], float)
            near = np.abs(f / f_main - 1) < w
            if near.any():
                k = int(np.argmax(np.where(near, np.abs(a), -1)))
                s1, s2 = np.abs(a[near]).sum(), (a[near] ** 2).sum()
                sc = np.sqrt(s2) / s1 if s1 > 0 else 1.0
                a[near] *= sc
                f[near] = f[k]
                ph[near] = ph[k]
            a[f > OVER_FROM * f_main] *= OVER_GAIN
            L['freq'], L['amp'], L['phase'] = f.tolist(), a.tolist(), ph.tolist()
    d['fix'] = d.get('fix', '') + '; 2026-12-19 (Kris, version D): glide x2, the main note one pitch, overtones -6 dB (tools/fit/roto_one_pitch.py)'
    json.dump(d, open(path, 'w'))


if __name__ == '__main__':
    for name, (fm, w) in MODELS.items():
        apply(os.path.join(ROOT, 'resources', 'models', name), fm, w)
        print('applied', name)
    sys.exit(0)
