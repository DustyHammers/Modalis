"""The copper snare's Wire Tension V3 (Kris, 2026-12-23: "Copper's head needs to change so fix that first then do V3 on
copper"): snare_wires.py's Snare3 with the copper's numbers (copper_wires.py), and the wires' choke on its head.
The choke: its wires-on and wires-off models share one head (the wires were fitted on top of the wires-off drum), so moving
the head toward wires off changed nothing. In the takes (round 8: medium, hardest head) the fundamental follows the wires-off
drum until about 45 ms, then loses 19 dB in 30 ms as the wires land back, and levels off. Here the head and rim shot's tones
below CUT x the main note (the fundamental's cluster) fall DEPTH dB, linear in dB, from T_LAND over RAMP after each hit;
looser (L) the wires land later (T_LAND / (1 - 0.5 L), the springs slackened as the contact's) and choke less (DEPTH (1 - L));
the tight side as the default. The plugin: Drum::setWireChoke (extra damping on those tones over the window).
Usage: copper_v3.py table OUT.json [ARTS] | copper_v3.py sweep ART LAYER OUT_BASE [TABLE]"""
import sys, os, copy, json, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
os.environ.setdefault('HU', '1.0'); import copper_wires as C; W = C.W
T_LAND, RAMP, DEPTH, CUT = 0.045, 0.030, 19.0, 1.24
M = os.path.join(W.ROOT, 'resources', 'models')
ON, OFF = os.path.join(M, 'SNRE_960_Copper14x7.json'), os.path.join(M, 'SNRE_960_Copper14x7_off.json')
def low(m):
    m = copy.deepcopy(m)
    for A in m['articulations'].values():
        for l in A['layers']: l['amp'] = [a if f < CUT * C.FMAIN else 0.0 for a, f in zip(l['amp'], l['freq'])]
    return m
def env(n, L):
    t = np.arange(n) / W.SR; return 10 ** (-DEPTH * (1 - L) * np.clip((t - T_LAND / (1 - 0.5 * L)) / RAMP, 0, 1) / 20)
class Copper3(W.Snare3):
    def post(s, x, m, vel, art, n, L):
        if art == 'side' or L >= 1: return x
        lo = C._render(low(m), vel, art, click=False, noise=False, n=n); e = env(len(lo[0]), L) - 1
        return x[0] + lo[0] * e, x[1] + lo[1] * e
if __name__ == '__main__':
    cmd = sys.argv[1]; S = Copper3(ON, OFF, OFF, cap=False)
    if cmd == 'table':
        arts = sys.argv[3].split(',') if len(sys.argv) > 3 else W.ARTS
        out = {'hnorm': S.hnorm, 'vels': W.VELS, 'Ls': W.LS, 'knobs': W.KNOBS, 'k': {}, 'lvl': {}}
        for art in arts:
            K_, G_ = [], []
            for vel in W.VELS:
                l0 = W.loudness(S.base(vel, art, 0.5)); krow, grow = [1.0], []
                for knob in W.KNOBS:
                    x, k = S.raw(knob, vel, art, n=0.65)
                    if knob > W.V0: krow.append(k)
                    grow.append(1.0 if knob == W.V0 else float(np.sqrt(l0 / W.loudness(x))))
                K_.append(krow); G_.append(grow)
                print(art, '%.3f' % vel, 'k', ' '.join('%.4g' % v for v in krow), '| lvl dB', ' '.join('%+.1f' % (20 * np.log10(v)) for v in grow), flush=True)
            out['k'][art] = K_; out['lvl'][art] = G_
        json.dump(out, open(sys.argv[2], 'w'), indent=1)
    elif cmd == 'sweep':
        art, lay, base = sys.argv[2], int(sys.argv[3]), sys.argv[4]; tab = json.load(open(sys.argv[5])) if len(sys.argv) > 5 else None
        vel = 1 - (lay - 1) / 6; steps = [0.0, 0.06, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0]
        H = [S.hit(v, vel, art, tab=tab) for v in steps] + [C._render(S.off, vel, art)]
        y = np.c_[np.concatenate([q[0] for q in H]), np.concatenate([q[1] for q in H])]
        np.save(base + '.npy', y); print('steps', steps, '+ wires off; peak %.2f' % np.abs(y).max())
