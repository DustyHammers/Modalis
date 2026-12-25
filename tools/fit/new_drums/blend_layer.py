"""New drums (2026-12-22, Kris: the wires-off rim shot's 4th hit (layer v4) has its own overtones; "it will need to adjust
to its neighbours for a smooth transition"): replace one layer's tones and noise by what the engine plays between its two
neighbours at the middle (the engine's own blend at fr=0.5: amplitudes and noise peaks blended in log, frequencies, decays,
glide weights and noise decays linearly, each slot's phase from the louder neighbour). The layer's stick attack is kept
unless ATTACK=neighbour (then the louder neighbour's, scaled to the blend's level).  Usage: blend_layer.py IN OUT V"""
import sys, json, copy, numpy as np, os
src, dst, V = sys.argv[1], sys.argv[2], int(sys.argv[3]); m = json.load(open(src))
i = V - 1; a, b = m['layers'][i - 1], m['layers'][i + 1]; l = m['layers'][i]
A1, A2 = np.array(a['amp']), np.array(b['amp'])
l['amp'] = np.exp(0.5 * np.log(A1 + 1e-9) + 0.5 * np.log(A2 + 1e-9)).tolist()
l['amp'] = [x if x > 1e-8 else 0.0 for x in l['amp']]
for k in ('freq', 'decay', 'glide_w'): l[k] = (0.5 * np.array(a[k]) + 0.5 * np.array(b[k])).tolist()
l['phase'] = np.where(A1 >= A2, np.array(a['phase']), np.array(b['phase'])).tolist()
for k in ('glide_g', 'glide_tau'):
    if k in l: l[k] = 0.5 * a[k] + 0.5 * b[k]
for key in ('noise', 'noise_r'):
    for n_, na, nb in zip(l[key], a[key], b[key]):
        n_['peak_rms'] = float(np.exp(0.5 * np.log(na['peak_rms'] + 1e-12) + 0.5 * np.log(nb['peak_rms'] + 1e-12)))
        n_['decay'] = 0.5 * na['decay'] + 0.5 * nb['decay']
if os.environ.get('ATTACK') == 'neighbour':
    src_l = a if A1.sum() >= A2.sum() else b; sc = float(np.sum(np.array(l['amp'])) / np.sum(np.array(src_l['amp'])))
    for key in ('transient', 'transient_r'):
        t = copy.deepcopy(src_l[key]); t['pulses'] = [[p[0], p[1], p[2] * sc] for p in t['pulses']]
        t['modes'] = [list(q[:-1]) + [q[-1] * sc] if False else q for q in t['modes']]; l[key] = t
m['articulations']['head']['layers'] = json.loads(json.dumps(m['layers']))
m['fix'] = m.get('fix', '') + f' + layer v{V} tones and noise blended from its neighbours (tools/blend_layer.py)'
json.dump(m, open(dst, 'w')); print('written', dst)
