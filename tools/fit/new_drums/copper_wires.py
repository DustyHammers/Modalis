"""The copper snare's Wire Tension in the Snare's way (Kris, 2026-12-23: "applying wire tension correctly now for copper"):
snare_wires.py (variant K) with the copper's own numbers. Its wires-on and wires-off models share their slots (the wires-on
model is the wires-off drum plus the fitted wires, docs/FITTING.md, the copper), so the target is the wires-off model as
it is. The knob's default 0.15 plays the wires-on model as fitted; the tight side (0 .. 0.15) is the copper's own range
toward tight 1 (sweep B, Kris 2026-12-13: its t -> s table's tight half, 0 .. 0.237, squeezed into 0 .. 0.15, with the
range's own loose anchors, 14 dB and 0.075 of the damping kept); the loose side is the Snare's (snare_wires.py). The head's
motion: the tones below 3.6 x the engine's main note (the strongest under 600 Hz, 210.8 Hz; the copper's 'f0' field is not
its main note).
Usage: copper_wires.py table ON TARGET OUT.json | copper_wires.py sweep ON TARGET ART VEL OUT.npy [old ON_MONO OFF_MONO]"""
import sys, os, json, copy, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import snare_wires as W
E = W.E; SR = W.SR
COPPER_T = [0.000, 0.042, 0.078, 0.110, 0.137, 0.161, 0.181, 0.198, 0.211, 0.222, 0.230, 0.235, 0.237, 0.245, 0.265, 0.297,
            0.341, 0.397, 0.466, 0.546, 0.638, 0.735, 0.829, 0.918, 1.000]   # the plugin's kCopperRangeT (sweep B)
W.TAB = COPPER_T[:13]; W.FIT_T = COPPER_T[12]; W.LOOSE_DB = 14.0; W.KEPT1 = 0.075
W.HU = float(os.environ.get('HU', W.HU)); W.XDB = float(os.environ.get('XDB', W.XDB))   # the head's share of the way to the target at L 1; the wires' rise (dB)
FMAIN = 210.84083691176616
_render = W.render
def render(m, vel, art, click=True, noise=True, amps=True, low_only=False, n=2.0):
    if low_only:   # the head's motion: below 3.6 x the main note
        m = copy.deepcopy(m)
        for a in m['articulations'].values():
            for l in a['layers']: l['amp'] = [x if f < 3.6 * FMAIN else 0.0 for x, f in zip(l['amp'], l['freq'])]
        low_only = False
    return _render(m, vel, art, click=click, noise=noise, amps=amps, low_only=low_only, n=n)
W.render = render
STEPS = [0.0, 0.06, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0]
def old_hit(on, off, knob, vel, art, n):
    """the copper's Wire Tension in the plugin now (sweep B over the whole knob, its wire sustain 1.15)"""
    s = float(np.interp(knob, COPPER_T, np.linspace(0, 1, len(COPPER_T)))); m = W.tight_model(on, off, s)
    for A in m['articulations'].values():
        for l in A['layers']:
            for b in l['noise'] + l.get('noise_r', []): b['decay'] /= 1.15
    return _render(m, vel, art, n=n)
if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'table':
        S = W.Snare(sys.argv[2], sys.argv[3]); out = {'hnorm': S.hnorm, 'vels': W.VELS, 'Ls': W.LS}
        for art in W.ARTS:
            rows = []
            for vel in W.VELS:
                row = [1.0]
                for L in W.LS[1:]:
                    m = W.head_model(S.on, S.tg, W.HU * L, L)
                    NS = W.render(m, vel, art, click=False, amps=False, n=0.65); T = W.render(m, vel, art, noise=False, n=0.65)
                    row.append(S.gains(L, vel, art, 0.65, NS=NS, T=T)[2])
                rows.append(row); print(art, '%.3f' % vel, ' '.join('%.5g' % x for x in row), flush=True)
            out[art] = rows
        json.dump(out, open(sys.argv[4], 'w'), indent=1)
    elif cmd == 'sweep':
        S = W.Snare(sys.argv[2], sys.argv[3]); art, vel, out = sys.argv[4], float(sys.argv[5]), sys.argv[6]
        H = [S.hit(v, vel, art, n=1.8) for v in STEPS]
        np.save(out, np.c_[np.concatenate([q[0] for q in H]), np.concatenate([q[1] for q in H])]); print('new done', 'hnorm %.4f' % S.hnorm)
        if len(sys.argv) > 7 and sys.argv[7] == 'old':
            on, off = json.load(open(sys.argv[8])), json.load(open(sys.argv[9]))
            H = [old_hit(on, off, v, vel, art, 1.8) for v in STEPS]
            np.save(out.replace('.npy', '_old.npy'), np.c_[np.concatenate([q[0] for q in H]), np.concatenate([q[1] for q in H])]); print('old done')
