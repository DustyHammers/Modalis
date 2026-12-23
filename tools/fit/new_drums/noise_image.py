"""The new stereo drums' noise held to one image (Kris, 2026-12-22: on the Snare "a particular tone or tones far left at
some middle/middle high velocity ... almost like reverb quality"). Each channel's noise layer was fitted on its own, so a
band could decay at different rates in L and R: the Snare head's 160-250 Hz bands at 7 /s in L and 11-22 /s in R, which
left its tail there 14-16 dB to the left, louder than the tones in those bands (a diffuse, reverb-like ring on one side).
Per layer and band:
 - L and R one decay rate (the geometric mean of the two);
 - the L/R level difference held within the drum's balance +- LMAX dB, as the modes (image_clamp.py; the balance the
   level-weighted median of the strong modes' differences), the band's power (L^2 + R^2) kept.
Usage: noise_image.py IN OUT [LMAX=6]"""
import sys, os, json, numpy as np
src, dst = sys.argv[1:3]; LMAX = float(os.environ.get('LMAX', 6))
m = json.load(open(src))
uL = np.array([complex(*u) for u in m['stereo']['uL']]); uR = np.array([complex(*u) for u in m['stereo']['uR']])
arts = m.get('articulations') or {'head': {'layers': m['layers']}}
A = np.max([np.abs(l['amp']) for a in arts.values() for l in a['layers']], 0)
lr = 20 * np.log10(np.abs(uL) / np.abs(uR)); strong = A > 0.02 * A.max(); w = A[strong] ** 2
o = np.argsort(lr[strong]); cw = np.cumsum(w[o]); centre = float(lr[strong][o][np.searchsorted(cw, cw[-1] / 2)])
worst_d = 0.0; worst_l = 0.0
def fix(layers):
    global worst_d, worst_l
    for l in layers:
        for bl, br in zip(l['noise'], l.get('noise_r', [])):
            a, b = bl['peak_rms'], br['peak_rms']
            if a <= 0 or b <= 0: continue
            dl, dr = max(bl['decay'], 1e-6), max(br['decay'], 1e-6); worst_d = max(worst_d, abs(np.log(dl / dr)))
            d = float(np.sqrt(dl * dr)); bl['decay'] = d; br['decay'] = d
            x = 20 * np.log10(a / b); worst_l = max(worst_l, abs(x - centre))
            t = 10 ** (np.clip(x, centre - LMAX, centre + LMAX) / 20); p = np.sqrt(a * a + b * b)
            bl['peak_rms'] = float(p * t / np.sqrt(1 + t * t)); br['peak_rms'] = float(p / np.sqrt(1 + t * t))
for name, a in arts.items():
    fix(a['layers'])
if 'articulations' in m and 'head' in m['articulations']: m['layers'] = m['articulations']['head']['layers']
m['fix'] = m.get('fix', '') + ' + noise layer one image: L and R one decay per band, levels within %+.1f +- %.0f dB (noise_image.py, Kris 2026-12-22)' % (centre, LMAX)
json.dump(m, open(dst, 'w'))
print('%s: balance %+.1f dB; decays were up to x%.1f apart between L and R, levels up to %.0f dB off the balance' % (os.path.basename(src), centre, np.exp(worst_d), worst_l))
