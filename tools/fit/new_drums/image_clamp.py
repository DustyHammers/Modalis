"""The new stereo drums' mode images held within the redone toms' range (Kris, 2026-12-22: "do the tom fix").
The new chain fitted each mode's image freely: some modes sit 14-21 dB to one side, some with the two sides 90+ degrees
apart (as a time difference up to 3.7 ms on Kick 1), so whichever of them a hit favours (Hit Variation, velocity) jumps
out hard left or right. The toms' strong modes stay within about +-7 dB and 45 degrees. Here, per slot:
 - the L/R level difference held within CENTRE +- LMAX dB (CENTRE: the drum's own balance, the median of its strong
   slots' differences weighted by their level);
 - the phase between the sides held within +-PMAX degrees;
 - |uL|^2 + |uR|^2 = 2 and uL + uR real and positive, as every stereo model (so each mode's level in the two ears
   together, and its mono phase, stay as fitted).
Other models whose images are this model's (the Snare's Wire Tension target) take the same images: --also.
Usage: image_clamp.py IN OUT [--also IN2 OUT2 ...] [LMAX=6] [PMAX=45]"""
import sys, os, json, numpy as np
args = sys.argv[1:]; src, dst = args[0], args[1]; also = []
if '--also' in args:
    i = args.index('--also'); rest = args[i + 1:]; also = list(zip(rest[0::2], rest[1::2]))
LMAX = float(os.environ.get('LMAX', 6)); PMAX = np.radians(float(os.environ.get('PMAX', 45)))
m = json.load(open(src)); K = m['K']
uL = np.array([complex(*u) for u in m['stereo']['uL']]); uR = np.array([complex(*u) for u in m['stereo']['uR']])
arts = m.get('articulations') or {'head': {'layers': m['layers']}}
A = np.max([np.abs(l['amp']) for a in arts.values() for l in a['layers']], 0)
lr = 20 * np.log10(np.abs(uL) / np.abs(uR)); dph = np.angle(uR / uL)
strong = A > 0.02 * A.max(); w = A[strong] ** 2; o = np.argsort(lr[strong]); cw = np.cumsum(w[o])
centre = float(lr[strong][o][np.searchsorted(cw, cw[-1] / 2)])
lr2 = np.clip(lr, centre - LMAX, centre + LMAX); d2 = np.clip(dph, -PMAX, PMAX)
t = 10 ** (lr2 / 20); a = np.sqrt(2) * t / np.sqrt(1 + t * t); b = np.sqrt(2) / np.sqrt(1 + t * t)
al = -np.arctan2(b * np.sin(d2), a + b * np.cos(d2))
nL = a * np.exp(1j * al); nR = b * np.exp(1j * (al + d2))
moved = (np.abs(lr2 - lr) > 1e-9) | (np.abs(d2 - dph) > 1e-9)
st = {'uL': [[float(z.real), float(z.imag)] for z in nL], 'uR': [[float(z.real), float(z.imag)] for z in nR]}
def out(mm, p):
    mm['stereo'] = st
    mm['fix'] = mm.get('fix', '') + ' + mode images within the toms\' range: L/R level %+.1f +- %.0f dB, phase within %.0f degrees (image_clamp.py, Kris 2026-12-22)' % (centre, LMAX, np.degrees(PMAX))
    json.dump(mm, open(p, 'w'))
out(m, dst)
for s2, d2p in also:
    m2 = json.load(open(s2)); assert m2['stereo'] == json.load(open(src))['stereo'], s2 + ': not the same images'
    out(m2, d2p)
print('%s: centre %+.1f dB; strong slots moved %d of %d (level was %+.1f..%+.1f, phase up to %.0f deg)' % (
    os.path.basename(src), centre, int((moved & strong).sum()), int(strong.sum()), lr[strong].min(), lr[strong].max(), np.degrees(np.abs(dph[strong]).max())))
