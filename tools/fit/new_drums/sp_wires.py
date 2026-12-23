"""The piccolo's and the Popcorn Snare's Wire Tension in the Snare's way (Kris, 2026-12-23: "the same for piccolo and
popcorn snares"): snare_wires.py (variant K) on their faux-stereo models. Their wires-off models are derived from the
wires-on ones (tools/snares_off.py) and share their slots, so the target is the wires-off model as it is. The default 0.15
plays the wires-on model as fitted; the tight side the Snare's (its t -> s steps and anchors, 7 dB and 0.3 kept); the loose
side the Snare's, the head HU of the way to the target. The head's motion: the tones below 3.6 x the engine's main note
(the strongest under 600 Hz: the piccolo 246.1 Hz, the Popcorn Snare 265.7 Hz). CAPS: the plugin's ring caps on the
render copies ([art, lo, hi, t60], ...; the piccolo's). Usage: sp_wires.py DRUM table ON TARGET OUT.json [ART ...] |
sp_wires.py DRUM sweep ON TARGET ART VEL OUT.npy   (DRUM: piccolo | popcorn)"""
import sys, os, json, copy, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import snare_wires as W
DRUM = sys.argv[1]
FMAIN = {'piccolo': 246.1, 'popcorn': 265.7}[DRUM]
CAPS = {'piccolo': [('head', 840.0, 1000.0, 0.35), ('rim', 840.0, 1000.0, 0.35), ('rim', 900.0, 1200.0, 0.35), ('rim', 200.0, 290.0, 0.4)],
        'popcorn': []}[DRUM]
W.HU = float(os.environ.get('HU', W.HU)); W.XDB = float(os.environ.get('XDB', W.XDB))
def capped(m):
    m = copy.deepcopy(m)
    for art, lo, hi, t in CAPS:
        if art not in m['articulations']: continue
        for l in m['articulations'][art]['layers']:
            for k, f in enumerate(l['freq']):
                if lo <= f <= hi: l['decay'][k] = max(l['decay'][k], 6.907755 / t)
    return m
_render = W.render
def render(m, vel, art, click=True, noise=True, amps=True, low_only=False, n=2.0):
    m = capped(m)
    if low_only:
        for a in m['articulations'].values():
            for l in a['layers']: l['amp'] = [x if f < 3.6 * FMAIN else 0.0 for x, f in zip(l['amp'], l['freq'])]
    return _render(m, vel, art, click=click, noise=noise, amps=amps, low_only=False, n=n)
W.render = render
STEPS = [0.0, 0.06, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0]
if __name__ == '__main__':
    cmd = sys.argv[2]
    if cmd == 'table':
        S = W.Snare(sys.argv[3], sys.argv[4]); out = {'hnorm': S.hnorm, 'HU': W.HU, 'XDB': W.XDB, 'vels': W.VELS, 'Ls': W.LS}
        arts = sys.argv[6:] or list(W.ARTS)
        for art in arts:
            rows = []
            for vel in W.VELS:
                row = [1.0]
                for L in W.LS[1:]:
                    m = W.head_model(S.on, S.tg, W.HU * L, L)
                    NS = W.render(m, vel, art, click=False, amps=False, n=0.65); T = W.render(m, vel, art, noise=False, n=0.65)
                    row.append(S.gains(L, vel, art, 0.65, NS=NS, T=T)[2])
                rows.append(row); print(art, '%.3f' % vel, ' '.join('%.5g' % x for x in row), flush=True)
            out[art] = rows
        json.dump(out, open(sys.argv[5], 'w'), indent=1)
    elif cmd == 'sweep':
        S = W.Snare(sys.argv[3], sys.argv[4]); art, vel, out = sys.argv[5], float(sys.argv[6]), sys.argv[7]
        H = [S.hit(v, vel, art, n=1.8) for v in STEPS]
        np.save(out, np.c_[np.concatenate([q[0] for q in H]), np.concatenate([q[1] for q in H])]); print('done', DRUM, art, 'hnorm %.4f' % S.hnorm)
