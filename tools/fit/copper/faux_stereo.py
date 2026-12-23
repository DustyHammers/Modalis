"""Faux stereo for a mono model (Kris, 2026-12-23: the copper snare's mono models, fitted on one mic, to sit as wide as the
stereo drums in the kit). Each slot gets a fixed image (one for every articulation and layer, as a stereo model's), drawn
once (seed) from the spread the stereo drums' modes have (the Snare and the redone toms, energy-weighted rms, by the slot's
frequency over the main note F0): L/R level difference N(0, 0.8 dB) and phase N(0, 8 deg) under 1.6 x F0, N(0, 2.9 dB),
N(0, 15 deg) to 3 x, N(0, 2.5 dB), N(0, 25 deg) to 6 x, N(0, 2.8 dB), N(0, 20 deg) above (log-interpolated between), held
within +-6 dB and +-45 deg; |uL|^2 + |uR|^2 = 2 and uL + uR real positive (each slot's amplitude and decay kept, so each ear
hears the mono model's level on average). The R channel's noise and stick attack: copies of L's (the plugin's noise share
then sets how alike they sound, as the Snare's). The same images go on every model given (the wires-on and wires-off pair
share their slots). Long rings stay centred (Kris, 2026-12-23: the copper's long 865 / 994 Hz rim tones, heard with a phase
between the ears after everything else had died, stood out and lingered): each slot's image scaled by
clip((T_FULL1 - T60) / (T_FULL1 - T_FULL0), 0, 1), T60 its longest ring in any articulation and layer of any model given
(full spread at T_FULL0 = 1 s and shorter, none at T_FULL1 = 2 s and longer). A model with one articulation stored as
top-level 'layers' (the octobans' old models, 2026-12-23) is read as its head. Usage: faux_stereo.py F0 SEED IN OUT [IN2 OUT2 ...]"""
import sys, json, copy, numpy as np
F0, seed = float(sys.argv[1]), int(sys.argv[2]); pairs = list(zip(sys.argv[3::2], sys.argv[4::2]))
ms = [json.load(open(a)) for a, _ in pairs]
arts = lambda m: m.get('articulations') or {'head': {'layers': m['layers']}}
K = len(arts(ms[0])['head']['layers'][0]['freq'])
for m in ms: assert len(arts(m)['head']['layers'][0]['freq']) == K and 'stereo' not in m
F = np.array(arts(ms[0])['head']['layers'][0]['freq'])
X = np.log([1.0, 1.6, 3.0, 6.0, 12.0]); SL = [0.8, 0.8, 2.9, 2.5, 2.8]; SP = [8, 8, 15, 25, 20]
x = np.log(np.clip(F / F0, 1.0, 12.0)); sl = np.interp(x, X, SL); sp = np.interp(x, X, SP)
rng = np.random.default_rng(seed); lr = np.clip(rng.normal(0, 1, K) * sl, -6, 6); dph = np.radians(np.clip(rng.normal(0, 1, K) * sp, -45, 45))
T0F, T1F = 1.0, 2.0
dmin = np.min([np.array(l['decay']) for m in ms for A in arts(m).values() for l in A['layers']], 0)
T60 = 6.907755 / np.maximum(dmin, 1e-9); wl = np.clip((T1F - T60) / (T1F - T0F), 0, 1); lr = lr * wl; dph = dph * wl
print('slots centred (ring 2 s or longer): %d, narrowed (1-2 s): %d of %d' % (int((wl == 0).sum()), int(((wl > 0) & (wl < 1)).sum()), K))
t = 10 ** (lr / 20); a = np.sqrt(2) * t / np.sqrt(1 + t * t); b = np.sqrt(2) / np.sqrt(1 + t * t)
al = -np.arctan2(b * np.sin(dph), a + b * np.cos(dph)); uL = a * np.exp(1j * al); uR = b * np.exp(1j * (al + dph))
st = {'uL': [[float(z.real), float(z.imag)] for z in uL], 'uR': [[float(z.real), float(z.imag)] for z in uR]}
for m, (_, dst) in zip(ms, pairs):
    m['stereo'] = st
    for A in arts(m).values():
        for l in A['layers']:
            l['noise_r'] = copy.deepcopy(l['noise'])
            if 'transient' in l: l['transient_r'] = copy.deepcopy(l['transient'])
    if 'layers' in m and 'articulations' in m: m['layers'] = m['articulations']['head']['layers']
    m['fix'] = m.get('fix', '') + ' + faux stereo: each slot a fixed image drawn from the stereo drums\' spread (main note %.0f Hz, seed %d), R noise and attack copies of L (faux_stereo.py, 2026-12-23)' % (F0, seed)
    json.dump(m, open(dst, 'w')); print('written', dst)
