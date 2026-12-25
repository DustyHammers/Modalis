"""Rim shots for the redone toms (2026-12-20), built as the old toms' were (tools/fit/sp/build_tom_rim.py): no source
recordings, the head struck near the edge plus Snare 2's hoop partials and crack moved to the tom's size.

rim shot = head struck at r 0.9 (the engine's mode shapes) + hoop/shell partials + hoop crack
 - head part: the tom's own head layers (v 1, 3, 5, 7 of 7), each slot x the strike gain at r 0.9, x Snare 2's
   rim / head level ratio at the same velocity; it keeps the head's glide weights below 1 kHz (none above: Kris,
   2026-12-20) and, in a stereo model, the head's image (the same slots, so the same uL / uR)
 - hoop/shell partials: Snare 2's 63 rim-only slots, below 2 kHz x (14 / D) (shell), above x (14 / D)^2 (hoop
   ring bending), decay rates with frequency (constant Q), level against the head as on the snare, no glide;
   centred (uL = uR = 1)
 - hoop crack: Snare 2's modelled rim transient, its modes moved the same way; centred (transient_r = transient)
 - noise: the tom head's own noise layers (noise, noise_r)
Levels against the head use the head's mono level ((L + R) / 2: each slot's amplitude x |uL + uR| / 2), so the
hoop and crack sit against the head as on the mono toms.

usage: python3 -I build_rim_stereo.py ENGINE_DIR DONOR.json IN.json OUT.json"""
import sys, json, copy
import numpy as np

sys.path.insert(0, sys.argv[1])
import engine as N

KD = 96   # Snare 2's head slots; its rim-only slots lie above


def scale_f(f, D):
    f = np.asarray(f, float)
    return np.where(f < 2000, f * (14 / D), f * (14 / D) ** 2)


def build(donor_path, in_path, out_path):
    m = json.load(open(in_path))
    assert 'articulations' not in m, 'already has articulations'
    name = in_path.split('/')[-1][:-5]
    D = next(v for k, v in N.NATIVE_IN.items() if name.startswith(k))
    stereo = 'stereo' in m
    dn = json.load(open(donor_path))
    H = dn['articulations']['head']['layers']; R = dn['articulations']['rim']['layers']
    ro = np.array([k for k in range(KD, len(H[0]['freq'])) if max(l['amp'][k] for l in R) > 0])
    L = m['layers']; K = len(L[0]['freq']); n_ro = len(ro); K2 = K + n_ro
    assert len(L) == 7, len(L)
    e = N.ModalDrum(in_path); e.strike_pos = 0.9; sg = e._strike_gain(); e.strike_pos = N.NATIVE_STRIKE
    if stereo:
        uL = np.array([complex(a, b) for a, b in m['stereo']['uL']]); uR = np.array([complex(a, b) for a, b in m['stereo']['uR']])
        mono = np.abs(uL + uR) / 2          # each slot's level in (L + R) / 2 per unit amplitude
    else:
        mono = np.ones(K)
    rim_layers = []
    for j, (hi, di) in enumerate(((0, 0), (2, 2), (4, 4), (6, 6))):   # tom layer, donor head layer at the same velocity
        rj = R[j]; hl = L[hi]; dh = H[di]
        Ad_head = np.array(dh['amp'][:KD]); Ad_rimshared = np.array(rj['amp'][:KD]); Ad_ro = np.array(rj['amp'])[ro]
        lvl_ratio = np.sqrt(np.sum(Ad_rimshared ** 2) / max(np.sum(Ad_head ** 2), 1e-20))
        ro_ratio = np.sqrt(np.sum(Ad_ro ** 2)) / max(np.sqrt(np.sum(Ad_head ** 2)), 1e-20)
        Ah = np.array(hl['amp']) * sg * lvl_ratio; Ph = np.array(hl['phase']) + np.where(Ah < 0, np.pi, 0.0); Ah = np.abs(Ah)
        head_norm = np.sqrt(np.sum((np.array(hl['amp']) * mono) ** 2))   # the head's mono level
        Fr = scale_f(np.array(rj['freq'])[ro], D); Dr = np.array(rj['decay'])[ro] * (Fr / np.array(rj['freq'])[ro])
        Ar = Ad_ro / max(np.sqrt(np.sum(Ad_ro ** 2)), 1e-20) * ro_ratio * head_norm
        lay = copy.deepcopy(hl)
        # no glide on the head part's partials above 1 kHz (Kris, 2026-12-20, choice B: struck near the edge they
        # sound strongly and, gliding as a centre hit's low modes do, slid down as a whistle on the 16"); below, the head's
        gw = [0.0 if f > 1000 else w for f, w in zip(hl['freq'], hl.get('glide_w', [1.0] * K))]
        lay.update(freq=list(hl['freq']) + Fr.tolist(), decay=list(hl['decay']) + Dr.tolist(), amp=Ah.tolist() + Ar.tolist(),
                   phase=Ph.tolist() + list(np.array(rj['phase'])[ro]), glide_w=gw + [0.0] * n_ro)
        tr = json.loads(json.dumps(rj['transient'])); g = head_norm / max(np.sqrt(np.sum(Ad_head ** 2)), 1e-20)
        tr['modes'] = [[float(scale_f(f, D)), d * float(scale_f(f, D)) / f, a * g, p] for f, d, a, p in tr['modes']]
        tr['pulses'] = [[t0, fp, a * g] for t0, fp, a in tr['pulses']]
        tr['burst'] = [[pk * g, tp, dd] for pk, tp, dd in tr['burst']]
        lay['transient'] = tr
        lay['noise'] = copy.deepcopy(hl['noise'])
        if stereo:
            lay['transient_r'] = copy.deepcopy(tr)       # the crack centred
            lay['noise_r'] = copy.deepcopy(hl['noise_r'])
        rim_layers.append(lay)
    fillF = np.r_[np.median([l['freq'] for l in L], 0), np.median([l['freq'][K:] for l in rim_layers], 0)]
    fillD = np.r_[np.median([l['decay'] for l in L], 0), np.median([l['decay'][K:] for l in rim_layers], 0)]
    head_layers = []
    for l in L:
        h = copy.deepcopy(l)
        h.update(freq=list(l['freq']) + fillF[K:].tolist(), decay=list(l['decay']) + fillD[K:].tolist(),
                 amp=list(l['amp']) + [0.0] * n_ro, phase=list(l['phase']) + [0.0] * n_ro)
        if 'glide_w' in l: h['glide_w'] = list(l['glide_w']) + [0.0] * n_ro
        head_layers.append(h)
    m['layers'] = head_layers
    m['articulations'] = {'head': {'source': name, 'layers': head_layers},
                          'rim': {'source': 'synthesized: the head at r 0.9 + Snare 2 hoop partials and crack (build_rim_stereo.py)',
                                  'layers': rim_layers}}
    if stereo:
        m['stereo']['uL'] = list(m['stereo']['uL']) + [[1.0, 0.0]] * n_ro   # the hoop centred
        m['stereo']['uR'] = list(m['stereo']['uR']) + [[1.0, 0.0]] * n_ro
    m['K'] = K2
    m['fix'] = m.get('fix', '') + ' + rim shot articulation synthesized (build_rim_stereo.py)'
    json.dump(m, open(out_path, 'w'))
    return D, K, K2, stereo


if __name__ == '__main__':
    print('%s: D %.0f", bank %d -> %d, stereo %s' % ((sys.argv[4],) + build(sys.argv[2], sys.argv[3], sys.argv[4])))
