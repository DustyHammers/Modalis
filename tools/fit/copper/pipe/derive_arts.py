"""Copper snare: the articulations with no recording, derived (no recorded audio).

1. Rim shot velocities. Each tuning has one rim shot, the hardest. Softer rim layers, one per head layer at
   the head layer's velocity, from it:
   - the slots the head also plays: amplitude changes as the head's own layers change from the hardest to
     that velocity (per slot, ratio clamped to 1/10 .. 3); every decay rate stays the hardest hit's;
   - the rim's own slots (the hoop and shell): duller with less force, -3 dB per octave above twice the main
     mode times (1 - v), as the roto-toms' softer layers;
   - the noise bands (wires, unresolved ring): level and decay change as the head's do, band by band;
   - the contact (pulses, modes, burst): a softer, longer contact: pulse peak frequency x (1 - 0.35 (1 - v)),
     the contact modes and burst duller by the same tilt.
2. Cross stick (side). None recorded. Snare 1's fitted cross stick against its rim shot (SNRE_720, locked,
   read only) gives, per 1/3 octave and per layer, how a cross stick differs from a rim shot on a snare
   (level, and energy-weighted decay); that change is applied to this drum's rim shot at the same velocity,
   so the cross stick keeps this drum's own body, shell and stainless hoop partials. Its contact (stick on
   the hoop, a hand on the head) is Snare 1's cross stick's modelled contact.
Usage: derive_arts.py <shared model> <f_main>   (in place)"""
import sys, json, copy, math, numpy as np
S1 = json.load(open('/home/claude/work/kit79/resources/models/SNRE_720_SPsnare1_shared.json'))
EDG = [100 * 2 ** (k / 3) for k in range(0, 24)]
def bidx(f): return int(np.clip(np.searchsorted(EDG, f, side='right') - 1, 0, len(EDG) - 2))
def pick(L, t): return L[int(round(t * (len(L) - 1)))]
def tilt_db(f, fm, v): return -3.0 * (1 - v) * max(math.log2(max(f, 1e-9) / (2 * fm)), 0.0)

def rim_layers(m, fm):
    H = m['articulations']['head']['layers']; R0 = m['articulations']['rim']['layers'][0]; nh = len(H)
    A0h, D0h = np.array(H[0]['amp']), np.array(H[0]['decay'])
    out = []
    for i in range(nh):
        v = 1 - i / (nh - 1); L = copy.deepcopy(R0); L['v'] = i + 1
        Ah, Dh = np.array(H[i]['amp']), np.array(H[i]['decay'])
        A, D, F = np.array(L['amp']), np.array(L['decay']), np.array(L['freq'])
        both = (A0h > 0) & (A > 0) & (Ah > 0)
        A[both] *= np.clip(Ah[both] / A0h[both], 0.1, 3.0)   # decay rates kept: a mode dies the same however hard it is struck
        own = (A > 0) & ~both
        A[own] *= 10 ** (np.array([tilt_db(f, fm, v) for f in F[own]]) / 20)
        L['amp'], L['decay'] = A.tolist(), D.tolist()
        for b, b0, bi in zip(L['noise'], H[0]['noise'], H[i]['noise']):
            b['peak_rms'] = float(b['peak_rms'] * np.clip(bi['peak_rms'] / max(b0['peak_rms'], 1e-12), 0.05, 3))
            b['decay'] = float(max(b['decay'] * np.clip(bi['decay'] / b0['decay'], 0.5, 2), 6.91))   # noise T60 at most 1 s, as every snare model
        tr = L['transient']; k = 1 - 0.35 * (1 - v)
        tr['pulses'] = [[t0, fp * k, a] for t0, fp, a in tr['pulses']]
        tr['modes'] = [[f, d, a * 10 ** (tilt_db(f, fm, v) / 20), p] for f, d, a, p in tr['modes']]
        from_burst = __import__('engine').BURST_BANDS
        tr['burst'] = [[pk * 10 ** (tilt_db(math.sqrt(lo * hi), fm, v) / 20), tp, d] for (pk, tp, d), (lo, hi) in zip(tr['burst'], from_burst)]
        out.append(L)
    return out

def band_stats(L):
    F, D, A = (np.array(L[k], float) for k in ('freq', 'decay', 'amp'))
    e = np.zeros(len(EDG) - 1); ld = np.full(len(EDG) - 1, np.nan); w = np.zeros(len(EDG) - 1); s = np.zeros(len(EDG) - 1)
    for f, d, a in zip(F, D, A):
        if a <= 0 or d <= 0: continue
        b = bidx(f); en = a * a / d; e[b] += en; w[b] += en; s[b] += en * math.log(d)
    ok = w > 0; ld[ok] = s[ok] / w[ok]
    return e, ld

def side_layers(m):
    R = m['articulations']['rim']['layers']; Sr = S1['articulations']['rim']['layers']; Ss = S1['articulations']['side']['layers']
    ns = len(Ss); out = []
    for j in range(ns):
        t = j / (ns - 1); s1s, s1r = Ss[j], pick(Sr, t)
        es, ds = band_stats(s1s); er, dr = band_stats(s1r)
        lvl = np.where((es > 0) & (er > 0), 0.5 * np.log(np.maximum(es, 1e-30) / np.maximum(er, 1e-30)), np.nan)
        dd = ds - dr
        def fill(x):
            ok = np.isfinite(x)
            return np.interp(np.arange(len(x)), np.where(ok)[0], x[ok])
        lvl, dd = np.clip(fill(lvl), math.log(10 ** (-30 / 20)), math.log(10 ** (12 / 20))), np.clip(fill(dd), math.log(1 / 1.5), math.log(4))   # a cross stick rings at most 1.5x a rim shot's
        L = copy.deepcopy(pick(R, t)); L['v'] = j + 1
        F, D, A = (np.array(L[k], float) for k in ('freq', 'decay', 'amp'))
        for k in range(len(F)):
            if A[k] > 0: b = bidx(F[k]); A[k] *= math.exp(lvl[b]); D[k] = max(D[k] * math.exp(dd[b]), 6.91 / 2.5)
        L['amp'], L['decay'] = A.tolist(), D.tolist()
        for b in L['noise']:
            bb = [x for x in s1s['noise'] if abs(math.log(x['lo'] / b['lo'])) < 0.05]; br = [x for x in s1r['noise'] if abs(math.log(x['lo'] / b['lo'])) < 0.05]
            if bb and br:
                b['peak_rms'] = float(b['peak_rms'] * np.clip(bb[0]['peak_rms'] / max(br[0]['peak_rms'], 1e-12), 0.01, 10))
                b['decay'] = float(max(b['decay'] * np.clip(bb[0]['decay'] / br[0]['decay'], 0.2, 5), 6.91))
        L['transient'] = copy.deepcopy(s1s['transient']); L.pop('click_modes', None)
        out.append(L)
    return out

if __name__ == '__main__':
    sys.path.insert(0, '/home/claude/work/kit79/prototype')
    path, fm = sys.argv[1], float(sys.argv[2]); m = json.load(open(path))
    m['articulations']['rim']['layers'] = rim_layers(m, fm)
    m['articulations']['side'] = {'source': 'derived from the rim shot with SNRE_720 (Snare 1) cross stick / rim shot change', 'layers': side_layers(m)}
    m['fix'] = m.get('fix', '') + ' + rim shot velocities and cross stick derived (tools/derive_arts.py)'
    json.dump(m, open(path, 'w'))
    print(path, 'rim layers', len(m['articulations']['rim']['layers']), 'side layers', len(m['articulations']['side']['layers']))
