"""Snares-off models derived from the measured wires-on/off pair (Snare 1 = SNRE_720 on, Snare 2 =
SNRE_722 off). Writes new model JSONs to /home/claude/work/snares_off/; the locked models are only read.

Per articulation (head, rim, side) and velocity layer (matched by relative position):
  - modal decay: the ratio off/on of the energy-weighted mean log decay rate, in bins of f / f_main
    (the body's modes scale with the head), applied to every slot of the target model;
  - noise bands below 1 kHz (the body's unresolved ring): level and decay ratios looked up by
    band centre / f_main; at and above 1 kHz (the wires, fixed in frequency): by absolute band.
    Noise T60 capped at 1 s as in every snare model.
Transient (contact pulses, modes, burst), amplitudes, phases and glide: unchanged.
"""
import json, math, os, sys, copy
import numpy as np

M = '/home/claude/tympanis/resources/models/'
ON, OFF = 'SNRE_720_SPsnare1_shared', 'SNRE_722_SPsnare2_shared'
FMAIN = {'SNRE_720_SPsnare1_shared': 214.5444877273516, 'SNRE_722_SPsnare2_shared': 206.554297,
         'SNRE_725_SPsnare4_shared': 265.7401261006034}
EDGES = np.array([0.0, 0.8, 0.92, 1.08, 1.3, 1.7, 2.3, 3.2, 4.5, 6.5, 9.5, 14, 22, 200.0])
WIRE_HZ = 1000.0
NOISE_T60_CAP = 1.0

def load(n): return json.load(open(M + n + '.json'))

def decay_curve(Lon, Loff, fon, foff):
    """log(d_off / d_on) per EDGES bin, empty bins filled from neighbours."""
    out = []
    for a, b in zip(EDGES[:-1], EDGES[1:]):
        vals = []
        for L, fm in ((Lon, fon), (Loff, foff)):
            F, D, A = (np.array(L[k], float) for k in ('freq', 'decay', 'amp'))
            x = F / fm; m = (A != 0) & (D > 0) & (x >= a) & (x < b)
            if m.sum() == 0: vals.append(None); continue
            w = A[m] ** 2 / D[m]
            vals.append(np.sum(w * np.log(D[m])) / np.sum(w))
        out.append(None if None in vals else vals[1] - vals[0])
    xs = [i for i, v in enumerate(out) if v is not None]
    return np.interp(range(len(out)), xs, [out[i] for i in xs])

def noise_ratios(Lon, Loff):
    """per band: (log level ratio, log decay ratio), band order as in the model."""
    r = []
    for bon, boff in zip(Lon['noise'], Loff['noise']):
        r.append((math.log(max(boff['peak_rms'], 1e-9) / max(bon['peak_rms'], 1e-9)),
                  math.log(boff['decay'] / bon['decay'])))
    return r

def at(curves, t):
    """curves sampled at relative layer positions 0..1; linear in t."""
    ts = np.linspace(0, 1, len(curves))
    return np.array([np.interp(t, ts, [c[k] for c in curves]) for k in range(len(curves[0]))])

def derive(target, out_name):
    on, off, tg = load(ON), load(OFF), load(target)
    fon, foff, ftg = FMAIN[ON], FMAIN[OFF], FMAIN[target]
    res = copy.deepcopy(tg)
    report = {}
    for art in tg['articulations']:
        Lon, Loff = on['articulations'][art]['layers'], off['articulations'][art]['layers']
        n = min(len(Lon), len(Loff))
        pick = lambda L, i: L[int(round(i * (len(L) - 1) / (n - 1)))]
        dc = [decay_curve(pick(Lon, i), pick(Loff, i), fon, foff) for i in range(n)]
        nr = [noise_ratios(pick(Lon, i), pick(Loff, i)) for i in range(n)]
        bands = [(b['lo'], b['hi']) for b in Lon[0]['noise']]
        T = res['articulations'][art]['layers']
        for li, L in enumerate(T):
            t = li / max(1, len(T) - 1)
            c = at(dc, t)
            F = np.array(L['freq']); x = F / ftg
            k = np.clip(np.searchsorted(EDGES, x, side='right') - 1, 0, len(c) - 1)
            L['decay'] = [float(d * math.exp(c[j])) for d, j in zip(L['decay'], k)]
            lvl = at([[q[0] for q in r] for r in nr], t); dcy = at([[q[1] for q in r] for r in nr], t)
            centres_on = np.array([math.sqrt(lo * hi) for lo, hi in bands])
            for b in L['noise']:
                cen = math.sqrt(b['lo'] * b['hi'])
                if cen >= WIRE_HZ:
                    j = int(np.argmin(np.abs(np.log(centres_on / cen))))
                else:  # the body: same place relative to the main mode
                    j = int(np.argmin(np.abs(np.log(centres_on / fon) - math.log(cen / ftg))))
                b['peak_rms'] = float(b['peak_rms'] * math.exp(lvl[j]))
                b['decay'] = float(max(b['decay'] * math.exp(dcy[j]), 6.91 / NOISE_T60_CAP))
            report.setdefault(art, []).append([round(float(math.exp(v)), 3) for v in c])
    res['fix'] = (tg.get('fix', '') + ' + snares off derived from the SNRE_720/722 wires-on/off pair (snares_off.py)')
    res['locked'] = False
    res['derived_from'] = {'target': target, 'on': ON, 'off': OFF, 'script': 'snares_off.py'}
    os.makedirs('/home/claude/work/snares_off', exist_ok=True)
    p = '/home/claude/work/snares_off/%s.json' % out_name
    json.dump(res, open(p, 'w'))
    return p, report

if __name__ == '__main__':
    p1, r1 = derive(ON, 'SNRE_720_snare1_OFF_derived')
    p4, r4 = derive('SNRE_725_SPsnare4_shared', 'SNRE_725_popcorn_OFF_derived')
    print(p1); print(p4)
    print('head decay ratio off/on per f/f_main bin, hardest layer:', r4['head'][0])
    print('                                          softest layer:', r4['head'][-1])
