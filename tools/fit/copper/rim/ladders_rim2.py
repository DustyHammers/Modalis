"""Rim shot ladders (127 .. 30), wires on and off: as now, and with ring caps (rim articulation, every layer: a slot in
[lo, hi] decays at least 6.91 / t60, as Drum::addRingCap). One gain for every file."""
import sys, json, copy, tempfile, os, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
R = '/home/claude/work/kit79/resources/models/'; SR = E.SR; VELS = (127, 110, 90, 70, 50, 30); GAP = 1.6
def capped(m, caps):
    M = json.load(open(R + m + '.json'))
    for L in M['articulations']['rim']['layers']:
        f = np.array(L['freq']); d = np.array(L['decay'])
        for lo, hi, t in caps: s = (f >= lo) & (f <= hi); d[s] = np.maximum(d[s], 6.907755 / t)
        L['decay'] = d.tolist()
    p = tempfile.mktemp(suffix='.json'); json.dump(M, open(p, 'w')); return p
out = {}; os.makedirs('out2', exist_ok=True)
for lab, caps in (('1_now', []), ('4_capC', json.load(open('capsC.json'))), ('5_capD', json.load(open('capsD.json'))), ('6_capE', json.load(open('capsE.json')))):
    for w, m in (('on', 'SNRE_960_Copper14x7'), ('off', 'SNRE_960_Copper14x7_off')):
        p = capped(m, caps); y = np.zeros(int((0.3 + GAP * len(VELS) + 1.5) * SR))
        for i, v in enumerate(VELS):
            d = E.ModalDrum(p, variation=False); d.strike(v / 127, 'rim'); s = d.render(int((GAP + 1.5) * SR))
            a = int((0.3 + GAP * i) * SR); y[a:a + len(s)] += s[:len(y) - a]
        out[f'copper_rimshot_wires_{w}_{lab}'] = y
g = 10 ** (-1 / 20) / max(np.abs(y).max() for y in out.values())
for k, y in out.items():
    sf.write(f'out2/{k}.wav', (y * g).astype(np.float32), SR, subtype='PCM_16')
    # each hit's tail: time to -40 and -60 dB (50 ms rms) and the level 0.6-1.2 s, re its peak window
    r = []
    for i in range(len(VELS)):
        s = (y * g)[int((0.3 + GAP * i) * SR):int((0.3 + GAP * i + GAP) * SR)]; w = int(0.05 * SR); kk = len(s) // w
        e = 10 * np.log10(np.mean(s[:kk * w].reshape(kk, w) ** 2, 1) + 1e-20); e -= e.max()
        t40 = (np.argmax(e < -40) + 1) * 0.05 if np.any(e < -40) else 99; t60 = (np.argmax(e < -60) + 1) * 0.05 if np.any(e < -60) else 99
        r.append(f'{t40:.2f}/{t60:.2f}')
    print(f'{k:36s} to -40/-60 dB (s) by velocity:', ' '.join(r))
