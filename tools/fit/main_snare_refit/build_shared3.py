"""Shared snare model from three fitted articulations (head, rim shot, cross stick), one resonator bank: as build_shared_gen.py
(slots whose median freq match within 0.5 % are the same oscillator; the rest articulation-only), with the cross stick
matched against the head + rim union. Each articulation keeps its own per-layer f/d/A/phase on every slot."""
import sys, json, numpy as np
HN, RN, SN, ON = sys.argv[1:5]
H, R, S = (json.load(open(f'models/{n}.json')) for n in (HN, RN, SN))
def med(m, key): return np.median(np.array([l[key] for l in m['layers']]), 0)
def match(fa, fb):
    pairs = sorted([(abs(fa[i] - fb[j]) / fa[i], i, j) for i in range(len(fa)) for j in range(len(fb)) if abs(fa[i] - fb[j]) / fa[i] < 0.005])
    ma = {}; mb = {}
    for e, i, j in pairs:
        if i not in ma and j not in mb: ma[i] = j; mb[j] = i
    return mb
fh, fr, fs = med(H, 'freq'), med(R, 'freq'), med(S, 'freq'); dh, dr, ds = med(H, 'decay'), med(R, 'decay'), med(S, 'decay')
mr = match(fh, fr); rim_only = [j for j in range(len(fr)) if j not in mr]
rslot = dict(mr); rslot.update({j: len(fh) + k for k, j in enumerate(rim_only)})
fu = np.r_[fh, fr[rim_only]]; du = np.r_[dh, dr[rim_only]]
ms = match(fu, fs); side_only = [j for j in range(len(fs)) if j not in ms]
sslot = dict(ms); sslot.update({j: len(fu) + k for k, j in enumerate(side_only)})
fill_f = np.r_[fu, fs[side_only]]; fill_d = np.r_[du, ds[side_only]]; K = len(fill_f)
def expand(layer, own):
    F = fill_f.copy(); D = fill_d.copy(); A = np.zeros(K); P = np.zeros(K)
    for src, dst in own.items():
        F[dst] = layer['freq'][src]; D[dst] = layer['decay'][src]; A[dst] = layer['amp'][src]; P[dst] = layer['phase'][src]
    out = dict(layer); out.update(freq=F.tolist(), decay=D.tolist(), amp=A.tolist(), phase=P.tolist()); return out
hl = [expand(l, {i: i for i in range(len(fh))}) for l in H['layers']]
rl = [expand(l, rslot) for l in R['layers']]; sl = [expand(l, sslot) for l in S['layers']]
out = dict(drum=ON, K=K, f0=H.get('f0'), glide_tau=H.get('glide_tau', 0.05), layers=hl,
           articulations={'head': {'source': HN, 'layers': hl}, 'rim': {'source': RN, 'layers': rl}, 'side': {'source': SN, 'layers': sl}},
           fix='shared snare: head + rim shot + cross stick articulations on one bank')
json.dump(out, open(f'models/{ON}.json', 'w'))
print(f'head {len(fh)}, rim {len(fr)} ({len(mr)} shared), side {len(fs)} ({len(ms)} shared) -> bank {K}')
