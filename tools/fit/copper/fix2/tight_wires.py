"""Tight wires for the copper snare's wires-on models (Kris, 2026-12-12: "at the tightest setting already seem to
sound very loose"): the recordings' wires ring long and barely damp the head, so the models are made tight, as the
Snare's are, and Wire Tension's loose end brings back what was recorded.
 - wire noise: every noise band from 1 kHz (half the change at 500 Hz, none below) rings x T60_SNARE / its median T60
   above 2.8 kHz (the hardest head layer), in every articulation and layer;
 - the wires' damping of the head: each slot under 1.5 kHz decays at least (wires-off model's local median rate) /
   (1 - share x S), share from the Snare's (docs/ENGINE.md, "Snare wire tension": 0.74 / 0.59 / 0.41 / 0.37 / 0.18 by
   band, here by f / f_main), S the strength (1: W1, 0.5: W2). Only ever more damping.
Usage: tight_wires.py ON.json OFF.json STRENGTH OUT.json F_MAIN (the wires-off main mode, Hz)"""
import sys, json, math, numpy as np
T60_SNARE = 0.39
SHARES = ((0.86, 0.74), (1.24, 0.59), (2.14, 0.41), (3.81, 0.37), (7.14, 0.18))
def share(fr):
    for top, s in SHARES:
        if fr < top: return s
    return 0.0
on_p, off_p, S, out, FM = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4], float(sys.argv[5])
A = json.load(open(on_p)); B = json.load(open(off_p))
fm = FM
hb = A['articulations']['head']['layers'][0]['noise']
t60 = float(np.median([6.91 / b['decay'] for b in hb if b['lo'] >= 2800]))
k = t60 / T60_SNARE
offL = B['articulations']['head']['layers'][-1]
fo, do = np.array(offL['freq']), np.array(offL['decay'])
def off_rate(f):
    m = (fo > f * 2 ** (-1 / 6)) & (fo < f * 2 ** (1 / 6)) & (fo < 1500)
    return float(np.median(do[m])) if m.any() else None
changed = 0
for art, a in A['articulations'].items():
    for L in a['layers']:
        for b in L['noise']:
            c = b['lo'] * b['hi']
            fc = math.sqrt(c)
            w = 0 if fc < 500 else 1 if fc >= 1000 else (fc - 500) / 500
            if k > 1: b['decay'] *= 1 + (k - 1) * w
        for j, f in enumerate(L['freq']):
            if f >= 1500 or S <= 0: continue
            r = off_rate(f)
            if r is None: continue
            tgt = r / (1 - share(f / fm) * S)
            if L['decay'][j] < tgt: L['decay'][j] = tgt; changed += 1
A['fix'] = A.get('fix', '') + '; tight wires (tight_wires.py, strength %g: wire bands x%.2f faster from 1 kHz, head damped by the wires as the Snare)' % (S, k)
json.dump(A, open(out, 'w'))
print('%s: wire T60 %.2f s -> x%.2f; %d slot decays raised (f_main %.1f)' % (on_p.split('/')[-1], t60, k, changed, fm))
