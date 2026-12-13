"""Velocity ladders, one articulation per file: model A (before) and model B (after), one common gain."""
import sys, os, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
SR = E.SR; VELS = (127, 110, 90, 70, 50, 30)
pairs = [s.split('=') for s in sys.argv[2:]]   # label=model.json
outdir = sys.argv[1]; os.makedirs(outdir, exist_ok=True); out = {}
for label, m in pairs:
    for art, lab, gap in (('head', 'head', 1.2), ('rim', 'rimshot', 1.4)):
        y = np.zeros(int((0.3 + gap * len(VELS) + 1.0) * SR))
        for i, vel in enumerate(VELS):
            d = E.ModalDrum(m, variation=False); d.strike(vel / 127, art)
            s = d.render(int((gap + 1.0) * SR)); a = int((0.3 + gap * i) * SR); y[a:a + len(s)] += s[:len(y) - a]
        out[f'{label}_{lab}'] = y
g = 10 ** (-1 / 20) / max(np.abs(y).max() for y in out.values())
for k, y in out.items(): sf.write(f'{outdir}/{k}.wav', (y * g).astype(np.float32), SR, subtype='PCM_16')
print('gain %.3f' % g, sorted(out))
