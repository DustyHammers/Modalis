import sys, os, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
SR = E.SR; VELS = (127, 110, 90, 70, 50, 30)
out = {}
for v in sys.argv[1:]:
    for wires, name in (('wires_on', 'SNRE_CM1_copperM_on_shared'), ('wires_off', 'SNRE_CM2_copperM_off_shared')):
        for art, lab, gap in (('head', 'head', 1.2), ('rim', 'rimshot', 1.4), ('side', 'crossstick', 1.0)):
            y = np.zeros(int((0.3 + gap * len(VELS) + 1.0) * SR))
            for i, vel in enumerate(VELS):
                d = E.ModalDrum(f'{v}/models/{name}.json', variation=False); d.strike(vel / 127, art)
                s = d.render(int((gap + 1.0) * SR)); a = int((0.3 + gap * i) * SR); y[a:a + len(s)] += s[:len(y) - a]
            out[f'copper_medium_{v}_{lab}_{wires}'] = y
g = 10 ** (-1 / 20) / max(np.abs(y).max() for y in out.values())
os.makedirs('out', exist_ok=True)
for k, y in out.items(): sf.write(f'out/{k}.wav', (y * g).astype(np.float32), SR, subtype='PCM_16')
print('gain %.3f' % g, len(out), 'files')
