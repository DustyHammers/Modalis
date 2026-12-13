"""Tension sweeps: one file per articulation and velocity, hits at t = 0, 1/8 .. 1; one gain for all files."""
import sys, os, json, tempfile, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/copper/wires/tools'); import tension2 as T2
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
ON = json.load(open('/home/claude/work/copper/med/v3e/models/SNRE_CM1_copperM_on_shared.json'))
OFF = json.load(open('/home/claude/work/copper/med/v3e/models/SNRE_CM2_copperM_off_shared.json'))
SR = E.SR; TS = [i / 8 for i in range(9)]; outdir = sys.argv[1]; os.makedirs(outdir, exist_ok=True)
paths = {}
As = T2.anchors(ON, OFF); PJ = json.load(open('/home/claude/work/copper/wires/models/tension_path5.json')); PATH = (PJ['t'], PJ['s'])
for t in TS:
    p = tempfile.mktemp(suffix='.json'); json.dump(T2.model(As, PATH, t), open(p, 'w')); paths[t] = p
out = {}
for art, lab, vel, gap in (('head', 'head_v127', 127, 1.3), ('head', 'head_v70', 70, 1.3), ('rim', 'rimshot_v127', 127, 1.4)):
    y = np.zeros(int((0.3 + gap * len(TS) + 1.0) * SR))
    for i, t in enumerate(TS):
        d = E.ModalDrum(paths[t], variation=False); d.strike(vel / 127, art); s = d.render(int((gap + 1.0) * SR))
        a = int((0.3 + gap * i) * SR); y[a:a + len(s)] += s[:len(y) - a]
    out[f'copper_tension_sweep_{lab}'] = y
g = 10 ** (-1 / 20) / max(np.abs(y).max() for y in out.values())
for k, y in out.items(): sf.write(f'{outdir}/{k}.wav', (y * g).astype(np.float32), SR, subtype='PCM_16')
# a check: the sound's change from hit to hit (as tension2_build measures it), hardest and medium hits
sys.argv = [sys.argv[0], '/tmp/_unused.json']
from scipy.signal import butter, sosfiltfilt
CENT = [200 * 2 ** (k / 3) for k in range(0, 18)]; WIN = [(0, 0.03), (0.03, 0.1), (0.1, 0.2), (0.2, 0.4)]
SOS = [butter(2, [c * 2 ** -(1 / 6), min(c * 2 ** (1 / 6), 0.45 * SR)], 'bandpass', fs=SR, output='sos') for c in CENT]
def feat(p):
    o = []
    for vel in (1.0, 0.55):
        d = E.ModalDrum(p, variation=False); d.strike(vel, 'head'); s = d.render(int(0.4 * SR))
        for sos in SOS:
            y = sosfiltfilt(sos, s) ** 2; o += [10 * np.log10(y[int(a * SR):int(b * SR)].mean() + 1e-20) for a, b in WIN]
    return np.array(o)
F = [feat(paths[t]) for t in TS]
def dist(a, b):
    w = 10 ** ((np.maximum(a, b) - np.maximum(a, b).max()) / 20)
    return float(np.sum(w * np.abs(a - b)) / np.sum(w))
print('change hit to hit (loudness-weighted dB):', ' '.join(f'{dist(F[i + 1], F[i]):.2f}' for i in range(len(TS) - 1)))
