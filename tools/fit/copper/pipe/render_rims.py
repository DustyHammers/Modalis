import sys, os, numpy as np
sys.path.insert(0, 'tools'); import render_set as R, morph as Mo
name, out = sys.argv[1], sys.argv[2]
ev = []; t = 0.3
for st in ('on', 'off'):
    for u in (Mo.UL, Mo.UH):
        for v in np.linspace(0.3, 1.0, 5): ev.append((t, st, u, 'rim', float(v))); t += 0.7
        ev.append((t, st, u, 'head', 0.9)); t += 0.7      # a head hit after each set, for comparison
        t += 0.6
R.write(name, R.seq(ev, t + 1.2), out)
