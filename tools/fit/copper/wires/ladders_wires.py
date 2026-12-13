"""Velocity ladders, wires on: the current model (engine) and wire fits (wiresim on the wires-off model); one gain."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/copper/wires/tools'); import wiresim as W
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
SR = E.SR; VELS = (127, 110, 90, 70, 50, 30)
OFF = '/home/claude/work/copper/med/v3e/models/SNRE_CM2_copperM_off_shared.json'
ON = '/home/claude/work/copper/med/v3e/models/SNRE_CM1_copperM_on_shared.json'
outdir = sys.argv[1]; os.makedirs(outdir, exist_ok=True); out = {}
for spec in sys.argv[2:]:
    label, src = spec.split('=')
    for art, lab, gap in (('head', 'head', 1.2), ('rim', 'rimshot', 1.4)):
        y = np.zeros(int((0.3 + gap * len(VELS) + 1.0) * SR))
        for i, vel in enumerate(VELS):
            n = int((gap + 1.0) * SR)
            if src == 'current':
                d = E.ModalDrum(ON, variation=False); d.strike(vel / 127, art); s = d.render(n)
            else:
                F = json.load(open(src)); s = W.render(OFF, vel / 127, F['P'], art=art, n=n, bands=F['band_gains'])
            a = int((0.3 + gap * i) * SR); y[a:a + len(s)] += s[:len(y) - a]
        out[f'{label}_{lab}'] = y
g = 10 ** (-1 / 20) / max(np.abs(y).max() for y in out.values())
for k, y in out.items():
    sf.write(f'{outdir}/{k}.wav', (y * g).astype(np.float32), SR, subtype='PCM_16')
    print(k, 'peak %.1f dBFS' % (20 * np.log10(np.abs(y * g).max())))
