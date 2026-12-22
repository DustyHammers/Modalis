"""New drums (2026-12-21): an empty stereo model to fit into, from a redone stereo tom's model (its layout only).
Keeps the 128 head slots' structure (freq/decay/amp/phase/glide_w per layer, the stereo images), the noise band
layout and the levels_kept flag; drops the rim articulation, the hoop slots and the edge data; every tone, noise band
and stick attack is emptied, to be refitted from the recordings (full_refit, hf_prune2, attack_fit, noise_refit).
Usage: skeleton.py TEMPLATE.json OUT.json NAME F0"""
import sys, json
src, dst, name, f0 = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
m = json.load(open(src)); K = 128; tmpl = m.get('drum', 'a redone tom')
for l in m['layers']:
    for k in ('freq', 'decay', 'amp', 'phase', 'glide_w'): l[k] = l[k][:K]
    l['amp'] = [0.0] * K
    for key in ('noise', 'noise_r'):
        for b in l[key]: b['peak_rms'] = 0.0
    for key in ('transient', 'transient_r'): l[key] = {'pulses': [], 'modes': [], 'burst': [[0.0] + list(b[1:]) for b in l[key]['burst']]}
m['stereo'] = {'uL': m['stereo']['uL'][:K], 'uR': m['stereo']['uR'][:K]}
m.pop('edge', None)
m['articulations'] = {'head': {'source': name, 'layers': m['layers']}}
m['K'] = K; m['f0'] = f0; m['drum'] = name; m.pop('locked', None)
m['fix'] = f'new model from Kris\'s stereo ladder recording (2026-12-21); layout from {tmpl}'
json.dump(m, open(dst, 'w')); print('written', dst)
