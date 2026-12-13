import sys, os, numpy as np
sys.path.insert(0, 'tools'); import render_set as R, morph as Mo
opt, out = sys.argv[1], sys.argv[2]
ev = []; t = 0.3
for art, step in (('rim', 0.75), ('side', 0.55)):
    for u in (Mo.UL, Mo.UH):
        for v in np.linspace(0.3, 1.0, 6): ev.append((t, 'on', u, art, float(v))); t += step
        t += 0.8
R.write(f'Copper_6{opt}_rimshots_then_cross_sticks_LOW_HIGH', R.seq(ev, t + 1.2), out)
