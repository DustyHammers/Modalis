import sys, numpy as np
sys.path.insert(0, 'tools'); import render_set as R, morph as Mo
out = sys.argv[1]
ev = []; t = 0.3
for u in (Mo.UL, Mo.UH):
    for v in np.linspace(0.3, 1.0, 6): ev.append((t, 'on', u, 'side', float(v))); t += 0.5
    t += 0.8
R.write('Copper_K_cross_stick_LOW_HIGH', R.seq(ev, t + 1.2), out)
ev = []; bpm = 96; b = 60 / bpm; t0 = 0.3
for bar in range(4):
    base = t0 + bar * 4 * b; xs = bar == 3
    for beat in (1, 3): ev.append((base + beat * b, 'on', 0.0, 'side' if xs else ('rim' if bar in (1, 2) else 'head'), 0.9 if not xs else 0.8))
    for g in (0.75, 1.75, 2.5, 3.25, 3.75):
        if not xs: ev.append((base + g * b, 'on', 0.0, 'head', 0.22 + 0.06 * (g % 1 > 0.5)))
for k, v in enumerate(np.linspace(0.35, 0.95, 8)): ev.append((t0 + 16 * b + k * b / 4, 'on', 0.0, 'head', float(v)))
ev.append((t0 + 18 * b, 'on', 0.0, 'rim', 1.0))
R.write('Copper_K_groove_tune0', R.seq(ev, t0 + 18 * b + 2.0), out)
