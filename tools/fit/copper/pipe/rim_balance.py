"""Rim shot: less steel rim, more head (Kris, 2026-12-12: "reduce level of rim compared to head, bring head up to
compensate"). Starting from v2b. In every rim layer:
 - the steel rim's part (rim_level.py's): rim-only slots at or above 1.3 kHz, contact modes and pulses at or
   above 1.3 kHz, contact burst bands above it: x G dB;
 - the head's part: every other slot (the head's own partials, and the low rim-only ones: head and shell): raised
   so the hit's energy over 0-300 ms through the engine is what it was (worked out on the hardest layer, the same
   gain for every layer). Noise bands (wires) and the cross stick untouched.
Usage: rim_balance.py <G dB> <model in> <model out> [head dB: a fixed head gain instead of the equal-energy one]"""
import sys, json, copy, os, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine
from engine import ModalDrum, SR
F_RIM = 1300.0; TMP = f'/tmp/cu/rb_{os.getpid()}.json'
def energy(m):
    json.dump(m, open(TMP, 'w')); e = ModalDrum(TMP, vel_range_db=0, variation=False); e.strike(1.0, art='rim')
    return float(np.sum(e.render(int(0.3 * SR)) ** 2))
def apply(m, g, h):
    A = m['articulations']; K = len(A['head']['layers'][0]['amp'])
    hu = [any(L['amp'][k] > 0 for L in A['head']['layers']) for k in range(K)]
    for L in A['rim']['layers']:
        for k in range(K):
            if L['amp'][k] > 0: L['amp'][k] *= g if (not hu[k] and L['freq'][k] >= F_RIM) else h
        T = L['transient']
        T['modes'] = [[f, d, a * (g if f >= F_RIM else 1.0), p] for f, d, a, p in T['modes']]
        T['pulses'] = [[t, fp, a * (g if fp >= F_RIM else 1.0)] for t, fp, a in T['pulses']]
        T['burst'] = [[pk * (g if lo >= F_RIM else 1.0), tp, d] for (pk, tp, d), (lo, hi) in zip(T['burst'], engine.BURST_BANDS)]
    return m
g_db, src, dst = float(sys.argv[1]), sys.argv[2], sys.argv[3]; g = 10 ** (g_db / 20)
m0 = json.load(open(src)); e0 = energy(m0); h = 1.0
if len(sys.argv) > 4: h = 10 ** (float(sys.argv[4]) / 20)
else:
  for it in range(6):
    e = energy(apply(copy.deepcopy(m0), g, h)); h *= float(np.clip(np.sqrt(e0 / e), 0.5, 2.0))
m = apply(copy.deepcopy(m0), g, h); e = energy(m); os.remove(TMP)
m['fix'] = m.get('fix', '') + f' + rim shot: steel {g_db:+.0f} dB, head {20*np.log10(h):+.1f} dB (rim_balance.py)'
json.dump(m, open(dst, 'w')); print(dst.split('/')[-2], dst.split('/')[-1][:20], 'steel %+.0f dB, head %+.1f dB, energy %+.2f dB' % (g_db, 20 * np.log10(h), 10 * np.log10(e / e0)))
