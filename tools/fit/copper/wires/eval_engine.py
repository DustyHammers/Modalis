"""The same objective for a plain engine model (the current wires-on model), and per-take band errors."""
import sys, json, numpy as np
mpath = sys.argv[3]
sys.argv = sys.argv[:3] + ['/tmp/x.json', '0']
src = open('/home/claude/work/copper/wires/tools/fit_wires.py').read().split("x0 = pack(")[0]; exec(src)
import engine as E
err = 0; rows = []
for vel, (x, T) in zip(VELS, TK):
    d = E.ModalDrum(mpath, variation=False); d.strike(vel, 'head'); y = d.render(NS)
    M = table(y[onset(y):][:NS] if onset(y) else y); e = float(np.sum(np.abs(M - T) * WB[:, None]) / (WB.sum() * M.shape[1])); err += e; rows.append(round(e, 2))
print('current model: weighted error %.2f dB' % (err / len(VELS)), 'per take', rows)
