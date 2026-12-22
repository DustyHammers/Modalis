"""Strike position's edge tones for the refitted Snare (Kris, 2026-12-22: "using the toms as the guide"), as the toms'
(tools/fit/toms_stereo/tools/strike_edge.py build() + strike_edge_models.py; S 3.5, alpha 0.2):
- the edge tones: one new slot per head tone above 1 kHz (a copy of it: its pitch per layer and phase, and its stereo
  image, so the image stays the head's), ringing as the recording rings at that pitch (the head layer's noise band decay
  there, at least 0.5/s), glide weight 0. They are new slots (the Snare's head, rim shot and cross stick slots are all
  in use), silent in every articulation's table, so every hit at the default position is the approved one;
- their levels: calibrated per 1/6 octave from 1 kHz so that, played alone, they hold the approved model's own energy in
  that band (tones and noise, no stick attack, 0-600 ms, each head layer at its velocity, 30 dB range), x S x the edge
  contact's spectrum (KEDGE 0.7, FC0 1 kHz, normalised at 3 kHz, at most 1.5);
- m['edge'] = {'amp': per head layer, 'alpha': 0.2}: the engine adds them from just past the default position
  (EDGE_DEAD) up to the rim, and the low modes ring up to 20 % shorter there.
Usage: snare_edge.py IN.json OUT.json [S]"""
import sys, json, copy, os
import numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
src, dst = sys.argv[1], sys.argv[2]; S = float(sys.argv[3]) if len(sys.argv) > 3 else 3.5
# REF (wires on): calibrate against the wires-off model (the same head without the wires' buzz; Kris 2026-12-22: the
# wires-on edge tones calibrated to the buzz came out shrill and grating)
REF = sys.argv[4] if len(sys.argv) > 4 else None
FC0 = 1000.0; KEDGE = 0.7; EDGES = 1000 * 2 ** (np.arange(0, 25) / 6); NH = 128
cf = lambda f: np.sqrt((1 + (f / FC0) ** 4) / (1 + (f / (FC0 / KEDGE)) ** 4)) - 1.0
m = json.load(open(src)); H = m['articulations']['head']['layers']; nl = len(H); K0 = m['K']
F0 = np.array([l['freq'][:NH] for l in H]); A0 = np.array([l['amp'][:NH] for l in H])
srcs = [k for k in range(NH) if F0[:, k].min() > 1000 and A0[:, k].max() > 0]
n = len(srcs); K = K0 + n
for art, a in m['articulations'].items():
    for i, l in enumerate(a['layers']):
        h = H[i]
        for k in srcs:
            l['freq'].append(h['freq'][k]); l['phase'].append(h['phase'][k]); l['glide_w'].append(0.0); l['amp'].append(0.0)
            b = [b for b in h['noise'] if b['lo'] <= h['freq'][k] < b['hi']]
            l['decay'].append(float(max(b[0]['decay'], 0.5)) if b else h['decay'][k])
m['layers'] = m['articulations']['head']['layers']
for ch in ('uL', 'uR'): m['stereo'][ch] = m['stereo'][ch] + [m['stereo'][ch][k] for k in srcs]
m['K'] = K
tmp = '/tmp/_se_%d' % os.getpid(); json.dump(m, open(tmp + 'a.json', 'w'))
# calibration: the new slots alone at amplitude 1, against the approved model (tones and noise, no attack), per band
t = copy.deepcopy(m)
for a in t['articulations'].values():
    for l in a['layers']:
        l['amp'] = [0.0] * K0 + [1.0] * n
        for b in l['noise'] + l.get('noise_r', []): b['peak_rms'] = 0.0
t['layers'] = t['articulations']['head']['layers']; json.dump(t, open(tmp + 'b.json', 'w'))
def band_e(y, lo, hi):
    s = y[:int(0.6 * E.SR)]; P = np.abs(np.fft.rfft(s)) ** 2; f = np.fft.rfftfreq(len(s), 1 / E.SR); return np.sum(P[(f >= lo) & (f < hi)])
edge = []
for i in range(nl):
    vel = 1 - i / (nl - 1)
    d = E.ModalDrum(REF or tmp + 'a.json', variation=False, vel_range_db=30, use_click=False); d.strike(vel, 'head'); a_, b_ = d.render2(int(0.7 * E.SR)); ref = (a_ + b_) / 2
    e = E.ModalDrum(tmp + 'b.json', variation=False, vel_range_db=30, use_click=False); e.strike(vel, 'head'); a_, b_ = e.render2(int(0.7 * E.SR)); y = (a_ + b_) / 2
    Fi = np.array(H[i]['freq']); AE = np.zeros(K)
    for lo, hi in zip(EDGES[:-1], EDGES[1:]):
        ks = [K0 + j for j in range(n) if lo <= Fi[K0 + j] < hi]
        if not ks: continue
        ra, rb = band_e(ref, lo, hi), band_e(y, lo, hi)
        if rb > 0: AE[ks] = np.sqrt(ra / rb)
    c = np.clip(np.maximum(cf(Fi), 0) / cf(3000.0), 0, 1.5)
    edge.append([float(x) for x in AE * S * c])
m['edge'] = {'amp': edge, 'alpha': 0.2,
             'note': f'strike position edge tones (tools/fit/new_drums/snare_edge.py, S {S}, alpha 0.2): {n} slots from {K0}, copies of the head tones above 1 kHz'}
m['fix'] = m.get('fix', '') + f' + strike position edge tones, {n} new slots (snare_edge.py, S {S}, alpha 0.2; Kris 2026-12-22)'
json.dump(m, open(dst, 'w')); print(os.path.basename(dst), 'edge slots', n, 'K', K)
for p in (tmp + 'a.json', tmp + 'b.json'): os.remove(p)
