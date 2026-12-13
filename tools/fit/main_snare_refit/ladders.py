"""Velocity ladders through the prototype engine (no variation, kit buzz none): the refit and the current Snare, one
articulation per file, one shared gain so levels compare."""
import sys, os, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
SR = E.SR; VELS = (127, 110, 90, 70, 50, 30); R = '/home/claude/work/kit79/resources/models'
SETS = {'refit': {'wires_on': sys.argv[1] + '/final/SNRE_MS1_main_on_shared.json', 'wires_off': sys.argv[1] + '/final/SNRE_MS2_main_off_shared.json'},
        'current': {'wires_on': R + '/SNRE_720_SPsnare1_shared.json', 'wires_off': R + '/SNRE_722_SPsnare2_shared.json'}}
out = {}
for tag, S in SETS.items():
    for wires, path in S.items():
        for art, lab, gap in (('head', 'head', 1.2), ('rim', 'rimshot', 1.4), ('side', 'crossstick', 1.0)):
            y = np.zeros(int((0.3 + gap * len(VELS) + 1.0) * SR))
            for i, vel in enumerate(VELS):
                d = E.ModalDrum(path, variation=False); d.strike(vel / 127, art)
                a = int((0.3 + gap * i) * SR); s = d.render(len(y) - a); y[a:a + len(s)] += s[:len(y) - a]
            out[f'mainsnare_{tag}_{lab}_{wires}'] = y
g = 10 ** (-1 / 20) / max(np.abs(y).max() for y in out.values())
os.makedirs(sys.argv[2], exist_ok=True)
for k, y in out.items(): sf.write(f'{sys.argv[2]}/{k}.wav', (y * g).astype(np.float32), SR, subtype='PCM_16')
print('gain %.3f' % g, len(out), 'files')
