"""The piccolo's and the Popcorn Snare's Wire Tension V3 (Kris, 2026-12-23): snare_wires.py's Snare3 with their numbers
(sp_wires.py: their main notes, the piccolo's ring caps). Their wires-off models are derived from the wires-on ones and share
their slots, so the target is the wires-off model as it is (no cap). The head all the way to it, the wires' noise split at
1-3 kHz, the rattle at the default's balance, each hit's level held at the default's.
Usage: sp_v3.py DRUM table OUT.json [ARTS] | sp_v3.py DRUM sweep ART LAYER OUT_BASE [TABLE]   (DRUM: piccolo | popcorn)"""
import sys, os, json, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import sp_wires as P; W = P.W
M = os.path.join(W.ROOT, 'resources', 'models')
ON, OFF = {'piccolo': ('SNRE_724_SPsnare3_shared', 'SNRE_724_SPsnare3_off_derived'),
           'popcorn': ('SNRE_725_SPsnare4_shared', 'SNRE_725_SPsnare4_off_derived')}[P.DRUM]
ON, OFF = os.path.join(M, ON + '.json'), os.path.join(M, OFF + '.json')
if __name__ == '__main__':
    cmd = sys.argv[2]; S = W.Snare3(ON, OFF, OFF, cap=False)
    if cmd == 'table':
        arts = sys.argv[4].split(',') if len(sys.argv) > 4 else W.ARTS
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
        json.dump(out, open(sys.argv[3], 'w'), indent=1)
    elif cmd == 'sweep':
        art, lay, base = sys.argv[3], int(sys.argv[4]), sys.argv[5]; tab = json.load(open(sys.argv[6])) if len(sys.argv) > 6 else None
        vel = 1 - (lay - 1) / 6; steps = [0.0, 0.06, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0]
        H = [S.hit(v, vel, art, tab=tab) for v in steps] + [W.render(S.off, vel, art)]
        y = np.c_[np.concatenate([q[0] for q in H]), np.concatenate([q[1] for q in H])]
        np.save(base + '.npy', y); print('steps', steps, '+ wires off; peak %.2f' % np.abs(y).max())
