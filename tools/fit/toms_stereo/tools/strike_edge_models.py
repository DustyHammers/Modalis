"""Strike position's edge tones into the stereo tom models (Kris, 2026-12-21: S 3.5, the 10" 5.0, alpha 0.2).
For each tom: strike_edge.build() made the edge tones (the head's silent hoop slots, each a copy of one of the head's
own high slots, ringing as the recording rings at that pitch) and their levels (calibrated per 1/6 octave to the
approved model's own top end), kept as <model>_p7.json and <model>_AE7.npy. This writes into resources/models/<model>.json:
the head layers' hoop slots (freq, decay, phase, glide weight 0; amplitude stays 0, so a head hit at the default is the
approved one) and m['edge'] = {'amp': per head layer, AE x S x the edge contact's spectrum (KEDGE 0.7, normalised at
3 kHz, at most 1.5), 'alpha': 0.2}. The engine (prototype/engine.py EDGE_DEAD) plays them.
Usage: strike_edge_models.py DATA_DIR (with the _p7.json and _AE7.npy files)"""
import sys, json, numpy as np
D = sys.argv[1]; FC0 = 1000.0; KEDGE = 0.7
cf = lambda f: np.sqrt((1 + (f / FC0) ** 4) / (1 + (f / (FC0 / KEDGE)) ** 4)) - 1.0
S = {'TOM_970_Tom10in': 5.0}
for n in ['TOM_970_Tom10in', 'TOM_971_Tom12in', 'TOM_972_Tom13in', 'TOM_973_Tom14in', 'TOM_974_Tom15in', 'TOM_975_Floor16in', 'TOM_976_Floor18in']:
    p = f'resources/models/{n}.json'; m = json.load(open(p)); q = json.load(open(f'{D}/{n}_p7.json')); AE = np.load(f'{D}/{n}_AE7.npy')
    K = len(m['layers'][0]['freq']); s = S.get(n, 3.5); edge = []
    for i, (l, lq) in enumerate(zip(m['layers'], q['layers'])):
        for k in range(K):
            if AE[:, k].max() > 0:
                assert max(x['amp'][k] for x in m['layers']) == 0
                for key in ('freq', 'decay', 'phase', 'glide_w'): l[key][k] = lq[key][k]
        F = np.array(l['freq']); c = np.clip(np.maximum(cf(F), 0) / cf(3000.0), 0, 1.5)
        edge.append([float(a) for a in AE[i] * s * c])
    m['articulations']['head']['layers'] = m['layers']
    m['edge'] = {'amp': edge, 'alpha': 0.2}
    json.dump(m, open(p, 'w'))
