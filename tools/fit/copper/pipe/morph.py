"""Copper snare: one drum tunable over +-4 semitones from two recorded tunings (Kris, 2026-12-11: "tunable +-4 as
the other models, with more accurate representation based on the samples we have for different tunings").

Tune 0 is the geometric middle of the two tunings' main modes (LOW 175.5 Hz, HIGH 231 Hz: 0 = 201.3 Hz,
LOW at -2.38 st, HIGH at +2.38 st). Between them the drum is a morph of the two fitted models; beyond them,
the nearer model retuned as every drum is (modes x r, decay rates x r^n, n the model's own loss law).

The morph, per articulation and velocity:
 - both models brought to the same velocity grid (v = 1, 0.75, 0.5, 0.25, 0) the way the engine blends layers
   (frequency and decay linear, amplitude in log, phase from the nearer layer);
 - slots paired across the tunings: a head partial moves with the tension (f_H / f_L within 4 % of the main
   modes' ratio), a shell or hoop partial doesn't (f_H / f_L within 0.6 %, above 700 Hz only: below it everything is the heads'); greedy by energy, one pair each;
 - a pair moves in log frequency, log decay and log amplitude by w = position between LOW and HIGH; a slot
   with no partner fades in or out with w; noise bands blend in log level; the contact transients crossfade.
Writes an engine model JSON (prototype/engine.py format)."""
import sys, json, copy, math, numpy as np
FL, FH = 175.5, 231.0; FC = math.sqrt(FL * FH)
UL, UH = 12 * math.log2(FL / FC), 12 * math.log2(FH / FC)
VGRID = [1.0, 0.75, 0.5, 0.25, 0.0]

def at_vel(layers, v):
    nl = len(layers); pos = (1 - v) * (nl - 1); i = int(math.floor(pos)); i2 = min(i + 1, nl - 1); fr = pos - i
    a, b = layers[i], layers[i2]
    L = copy.deepcopy(a if fr < 0.5 else b)
    L['freq'] = ((1 - fr) * np.array(a['freq']) + fr * np.array(b['freq'])).tolist()
    L['decay'] = ((1 - fr) * np.array(a['decay']) + fr * np.array(b['decay'])).tolist()
    L['amp'] = np.exp((1 - fr) * np.log(np.array(a['amp']) + 1e-9) + fr * np.log(np.array(b['amp']) + 1e-9)).tolist()
    L['amp'] = [0.0 if x < 2e-9 else x for x in L['amp']]
    for nb, na, nbb in zip(L['noise'], a['noise'], b['noise']):
        nb['peak_rms'] = float(math.exp((1 - fr) * math.log(na['peak_rms'] + 1e-12) + fr * math.log(nbb['peak_rms'] + 1e-12)))
        nb['decay'] = float((1 - fr) * na['decay'] + fr * nbb['decay'])
    tr = {'pulses': [[t, f, x * (1 - fr)] for t, f, x in a['transient']['pulses']] + [[t, f, x * fr] for t, f, x in b['transient']['pulses']],
          'modes': [[f, d, x * (1 - fr), p] for f, d, x, p in a['transient']['modes']] + [[f, d, x * fr, p] for f, d, x, p in b['transient']['modes']],
          'burst': [[math.exp((1 - fr) * math.log(p1 + 1e-12) + fr * math.log(p2 + 1e-12)), (1 - fr) * t1 + fr * t2, (1 - fr) * d1 + fr * d2]
                    for (p1, t1, d1), (p2, t2, d2) in zip(a['transient']['burst'], b['transient']['burst'])]}
    L['transient'] = tr; L.pop('click_modes', None)
    return L

def pairs(ML, MH):
    """slot pairs from the median over every layer and articulation of each model"""
    def med(M):
        F = np.median(np.array([l['freq'] for a in M['articulations'].values() for l in a['layers']]), 0)
        E = np.max(np.array([np.array(l['amp']) ** 2 / np.maximum(np.array(l['decay']), 0.5) for a in M['articulations'].values() for l in a['layers']]), 0)
        return F, E
    fl, el = med(ML); fh, eh = med(MH); ratio = FH / FL
    cand = []
    for i in range(len(fl)):
        for j in range(len(fh)):
            r = fh[j] / fl[i]
            if abs(math.log(r / ratio)) < 0.04 or (abs(math.log(r)) < 0.006 and fl[i] > 700):
                cand.append((-(math.sqrt(el[i] * eh[j])), i, j))
    cand.sort(); pl, ph = {}, {}
    for _, i, j in cand:
        if i not in pl and j not in ph: pl[i] = j; ph[j] = i
    return pl, [i for i in range(len(fl)) if i not in pl], [j for j in range(len(fh)) if j not in ph]

def morph(ML, MH, w):
    pl, onlyL, onlyH = pairs(ML, MH)
    order = [(i, j) for i, j in pl.items()] + [(i, None) for i in onlyL] + [(None, j) for j in onlyH]
    out = dict(drum='SNRE_CU_copper_morph', K=len(order), f0=FC, glide_tau=0.05, articulations={})
    for art in ML['articulations']:
        layers = []
        for k, v in enumerate(VGRID):
            a, b = at_vel(ML['articulations'][art]['layers'], v), at_vel(MH['articulations'][art]['layers'], v)
            F, D, A, P = [], [], [], []
            for i, j in order:
                if i is not None and j is not None:
                    fa, fb, da, db, aa, ab = a['freq'][i], b['freq'][j], a['decay'][i], b['decay'][j], a['amp'][i], b['amp'][j]
                    F.append(math.exp((1 - w) * math.log(fa) + w * math.log(fb))); D.append(math.exp((1 - w) * math.log(max(da, 1e-3)) + w * math.log(max(db, 1e-3))))
                    if aa > 0 and ab > 0: A.append(math.exp((1 - w) * math.log(aa) + w * math.log(ab)))
                    else: A.append((1 - w) * aa + w * ab)
                    P.append(a['phase'][i] if w < 0.5 else b['phase'][j])
                elif i is not None:
                    F.append(a['freq'][i]); D.append(a['decay'][i]); A.append((1 - w) * a['amp'][i]); P.append(a['phase'][i])
                else:
                    F.append(b['freq'][j]); D.append(b['decay'][j]); A.append(w * b['amp'][j]); P.append(b['phase'][j])
            L = copy.deepcopy(a); L.update(v=k + 1, freq=F, decay=D, amp=A, phase=P, glide_g=0.0, glide_tau=0.05)
            for nb, na, nbb in zip(L['noise'], a['noise'], b['noise']):
                nb['peak_rms'] = float(math.exp((1 - w) * math.log(na['peak_rms'] + 1e-12) + w * math.log(nbb['peak_rms'] + 1e-12)))
                nb['decay'] = float((1 - w) * na['decay'] + w * nbb['decay'])
            L['transient'] = {'pulses': [[t, f, x * (1 - w)] for t, f, x in a['transient']['pulses']] + [[t, f, x * w] for t, f, x in b['transient']['pulses']],
                              'modes': [[f, d, x * (1 - w), p] for f, d, x, p in a['transient']['modes']] + [[f, d, x * w, p] for f, d, x, p in b['transient']['modes']],
                              'burst': [[math.exp((1 - w) * math.log(p1 + 1e-12) + w * math.log(p2 + 1e-12)), (1 - w) * t1 + w * t2, (1 - w) * d1 + w * d2]
                                        for (p1, t1, d1), (p2, t2, d2) in zip(a['transient']['burst'], b['transient']['burst'])]}
            layers.append(L)
        out['articulations'][art] = {'source': 'morph', 'layers': layers}
    out['layers'] = out['articulations']['head']['layers']
    return out, (len(pl), len(onlyL), len(onlyH))

def loss_law(M):
    L = M['articulations']['head']['layers'][0]; F, D, A = (np.array(L[k]) for k in ('freq', 'decay', 'amp'))
    s = np.argsort(-(A ** 2 / np.maximum(D, .5)))[:60]
    return float(np.clip(np.polyfit(np.log(F[s]), np.log(D[s]), 1)[0], 0.5, 1.3))

def retune(M, st, n):
    r = 2 ** (st / 12); M = copy.deepcopy(M)
    for a in M['articulations'].values():
        for L in a['layers']:
            L['freq'] = [f * r for f in L['freq']]; L['decay'] = [d * r ** n for d in L['decay']]
    M['layers'] = M['articulations']['head']['layers']
    return M

def model_at(ML, MH, u):
    if u <= UL: return retune(morph(ML, MH, 0.0)[0], u - UL, loss_law(ML))
    if u >= UH: return retune(morph(ML, MH, 1.0)[0], u - UH, loss_law(MH))
    return morph(ML, MH, (u - UL) / (UH - UL))[0]

if __name__ == '__main__':
    ML, MH = (json.load(open(p)) for p in sys.argv[1:3]); u = float(sys.argv[3])
    m = model_at(ML, MH, u); json.dump(m, open(sys.argv[4], 'w'))
    print('tune %+.1f st: K %d, pairs/LOW only/HIGH only %s, loss law LOW %.2f HIGH %.2f' % (u, m['K'], morph(ML, MH, 0.5)[1], loss_law(ML), loss_law(MH)))
