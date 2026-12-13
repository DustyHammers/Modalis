"""Roto-tom model JSON (prototype/engine.py's format) from a fit: the recorded hit as the hardest layer and
softer layers derived from it (one velocity recorded per roto-tom): glide ~ v^2 (tension modulation goes with
the square of the amplitude), overtones darker on softer hits (stick contact longer), the contact burst and
noise following."""
import json, numpy as np, sys
sys.path.insert(0, '/home/claude/work/roto/tools')
import fit as F_

VELS = [1.0, 0.75, 0.5, 0.25, 0.0]

def layer(m, v):
    F, D, A, P = m['F'], m['D'], m['A'], m['P']
    fm = m['f_main']
    soft = 1 - v
    # darker on softer hits: -3 dB per octave above twice the main mode, times (1 - v)
    tilt = -3.0 * soft * np.log2(np.maximum(F / (2 * fm), 1.0))
    a = A * 10 ** (tilt / 20)
    noise = []
    for b in m['noise']:
        fc = np.sqrt(b['lo'] * b['hi'])
        t = -3.0 * soft * max(np.log2(fc / (2 * fm)), 0.0)
        noise.append(dict(b, peak_rms=b['peak_rms'] * 10 ** (t / 20)))
    burst = []
    for (pk, tp, d), (lo, hi) in zip(m['burst'], F_.BURST_BANDS):
        fc = np.sqrt(lo * hi)
        t = -6.0 * soft - 3.0 * soft * max(np.log2(fc / 1000.0), 0.0)   # the contact softer and duller
        burst.append([pk * 10 ** (t / 20), tp * (1 + 0.6 * soft), d / (1 + 0.6 * soft)])
    return dict(v=v, freq=list(map(float, F)), decay=list(map(float, D)), amp=list(map(float, a)), phase=list(map(float, P)),
                glide_g=float(m['g'] * v * v), glide_tau=float(m['tau']), noise=noise, snr=0.0, len=int(m['len']),
                transient=dict(modes=[], pulses=[], burst=burst))

def build(npy, name):
    import refine as R
    m, y, yr, res = F_.fit(npy)
    R.refine(m, y)
    head = [layer(m, v) for v in VELS]
    out = dict(drum=name, K=len(m['F']), glide_tau=m['tau'], f0=m['f_main'],
               fix='roto-tom prototype 2026-12-11: one recorded velocity, softer layers derived',
               articulations=dict(head=dict(source=name, layers=head)))
    return out, m

# ---------------- the rim shot (no roto-tom rim shots were recorded) ----------------
TOM1 = '/home/claude/tympanis/resources/models/TOM_729_SPtom1_DRY7S.json'
RIM_VELS = [1.0, 2 / 3, 1 / 3, 0.0]

def strike_gain_at(path, r):
    sys.path.insert(0, '/home/claude/tympanis/prototype')
    import engine as E
    d = E.ModalDrum(path, variation=False)
    d.strike_pos = r
    return np.asarray(d._strike_gain())

def add_rim(out, m, size_in, head_json_path):
    """A roto-tom rim shot as the toms' (claude/tympanis-side-sticks-and-tom-rim-shots.md): the head struck near the
    edge (r 0.9, its own glide), plus Tom 1's synthesized hoop ring and crack moved to this rim's size; no shell
    partials (a roto-tom has no shell): Tom 1's rim-only slots below 2 kHz (its shell) are left out."""
    tom = json.load(open(TOM1))
    th = tom['articulations']['head']['layers']; tr = tom['articulations']['rim']['layers']
    rimonly = np.where(np.array(th[0]['amp']) == 0)[0]
    hoop = [k for k in rimonly if tr[0]['freq'][k] >= 2000.0]
    s = (10.0 / size_in) ** 2            # the hoop's ring bends with the rim's size (as the toms' did from the snare)
    # the hoop and crack keep their level against the head as on Tom 1: the two heads' levels as the engine plays
    # them (the first 50 ms of a full hit)
    sys.path.insert(0, '/home/claude/tympanis/prototype')
    import engine as E
    def lvl(path):
        d = E.ModalDrum(path, variation=False); d.strike(1.0)
        x = d.render(int(0.05 * 44100)); return np.sqrt(np.mean(x ** 2))
    Etom, Eroto = lvl(TOM1), lvl(head_json_path)
    g09 = strike_gain_at(head_json_path, 0.9)
    K = len(m['F']); nh = len(hoop)
    # the head articulation gets the hoop slots, silent (one shared bank)
    for L in out['articulations']['head']['layers']:
        L['freq'] += [tr[0]['freq'][k] * s for k in hoop]
        L['decay'] += [tr[0]['decay'][k] * s for k in hoop]
        L['amp'] += [0.0] * nh
        L['phase'] += [0.0] * nh
    rim = []
    for j, v in enumerate(RIM_VELS):
        L = layer(m, v)
        t = tr[j]
        # no boost below the main mode (the strike-position model's clip lets those rise up to 2x at the rim)
        gg = np.where(np.array(m['F']) < 0.9 * m['f_main'], np.minimum(np.abs(g09), 1.0) * np.sign(g09), g09)
        ag = np.array(L['amp']) * gg
        L['phase'] = list(map(float, np.array(L['phase']) + np.pi * (ag < 0)))   # a negative gain: the mode's sign
        L['amp'] = list(map(float, np.abs(ag))) + [t['amp'][k] * Eroto / Etom for k in hoop]
        L['freq'] += [t['freq'][k] * s for k in hoop]
        L['decay'] += [t['decay'][k] * s for k in hoop]
        L['phase'] += [t['phase'][k] for k in hoop]
        L['glide_w'] = [1.0] * K + [0.0] * nh
        tt = json.loads(json.dumps(t['transient']))
        if tt.get('modes'):
            tt['modes'] = [[f * (s if f >= 2000 else 10.0 / size_in), d * (s if f >= 2000 else 10.0 / size_in), a * Eroto / Etom, p] for f, d, a, p in tt['modes']]
        tt['pulses'] = [[t0, fp, a * Eroto / Etom] for t0, fp, a in tt.get('pulses', [])]
        tt['burst'] = [[pk * Eroto / Etom, tp, d] for pk, tp, d in tt.get('burst', [])]
        L['transient'] = tt
        L['v'] = v
        rim.append(L)
    out['articulations']['rim'] = dict(source='synthesized: the roto-tom head at r 0.9 + Tom 1\'s hoop ring and crack at %g" (no shell)' % size_in, layers=rim)
    out['K'] = K + nh
    return out

def match_rim_to_tom1(path, iters=3):
    """The rim shot's low and mid bands (below 2 kHz) set against the head as Tom 1's rim shot is against its
    head (its head part only; the hoop and crack as built)."""
    sys.path.insert(0, '/home/claude/tympanis/prototype')
    import engine as E, compare as C
    def diff(p):
        o = {}
        for art in ('head', 'rim'):
            d = E.ModalDrum(p, variation=False); d.strike(1.0, art=art); o[art] = d.render(int(0.3 * 44100))
        Lh, Lr = C.levels(o['head']), C.levels(o['rim'])
        return np.mean(Lr[:, 1:3] - Lh[:, 1:3], 1)
    ref = diff(TOM1)
    m = json.load(open(path))
    K = len(m['articulations']['head']['layers'][0]['amp']) - sum(1 for a in m['articulations']['head']['layers'][0]['amp'] if a == 0)
    for _ in range(iters):
        e = diff(path) - ref
        for L in m['articulations']['rim']['layers']:
            for k in range(K):
                f = L['freq'][k]
                for b, (lo, hi) in enumerate(C.BANDS):
                    if lo <= f < hi and hi <= 2000 and e[b] > 0:
                        L['amp'][k] *= 10 ** (-0.7 * e[b] / 20)
        json.dump(m, open(path, 'w'))
    return diff(path) - ref

def match_crack_peak(path, iters=3):
    """The rim shot's attack peak against the head's as Tom 1's (+2.6 dB): the crack's level set to it."""
    sys.path.insert(0, '/home/claude/tympanis/prototype')
    import engine as E
    def ratio(p):
        o = {}
        for art in ('head', 'rim'):
            d = E.ModalDrum(p, variation=False); d.strike(1.0, art=art); o[art] = d.render(1323)
        return 20 * np.log10(np.abs(o['rim']).max() / np.abs(o['head']).max())
    ref = ratio(TOM1)
    m = json.load(open(path))
    for _ in range(iters):
        e = ratio(path) - ref
        g = 10 ** (-e / 20)
        for L in m['articulations']['rim']['layers']:
            t = L['transient']
            t['modes'] = [[f, d, a * g, p] for f, d, a, p in t.get('modes', [])]
            t['pulses'] = [[t0, fp, a * g] for t0, fp, a in t.get('pulses', [])]
            t['burst'] = [[pk * g, tp, d] for pk, tp, d in t.get('burst', [])]
        json.dump(m, open(path, 'w'))
    return ratio(path) - ref

SIZES = {'TOM_950': 8.0, 'TOM_951': 10.0, 'TOM_952': 12.0}

if __name__ == '__main__':
    import os
    for p in sys.argv[1:]:
        name = os.path.basename(p)[:-4]
        out, m = build(p, name)
        path = '/home/claude/work/roto/models/' + name + '.json'
        json.dump(out, open(path, 'w'))                     # head only (for the strike gain)
        out = add_rim(out, m, SIZES[name[:7]], path)
        out['size_in'] = SIZES[name[:7]]
        json.dump(out, open(path, 'w'))
        e = match_rim_to_tom1(path)
        print('   rim attack peak against Tom 1\'s: %+.1f dB' % match_crack_peak(path))
        print('   rim vs head against Tom 1\'s, below 2 kHz: worst %+.1f dB' % e[[b for b, (lo, hi) in enumerate(__import__('compare').BANDS) if hi <= 2000]].max())
        print(name, 'K', out['K'], 'f0 %.1f' % out['f0'], 'band error median %.2f dB' % m['score'])



