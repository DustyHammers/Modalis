"""Rim shot: the steel rim's part turned down against the head's (Kris, 2026-12-12: "reduce the level of the steel
rim relative to the head sound ... not hearing enough head in the rimshot").
The steel rim's part, in every rim layer: the slots only the rim shot plays (amplitude 0 in every head layer) at
or above F_RIM (the hoop; below it they are head and shell partials the fit placed apart from the head's), the
contact modes and pulses at or above F_RIM (the stick's crack on the hoop), and the contact burst bands above it.
All scaled by G dB. The head's slots, the low rim-only slots (the copper shell's 883 / 1118 Hz kept) and the
noise bands (wires) untouched. Cross stick untouched.
Usage: rim_level.py <G dB> <model in> <model out> [F_RIM Hz, default 1300]"""
import sys, json, math
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine
g_db, src, dst = float(sys.argv[1]), sys.argv[2], sys.argv[3]; F_RIM = float(sys.argv[4]) if len(sys.argv) > 4 else 1300.0
g = 10 ** (g_db / 20); m = json.load(open(src)); A = m['articulations']
K = len(A['head']['layers'][0]['amp']); head_used = [any(L['amp'][k] > 0 for L in A['head']['layers']) for k in range(K)]
n = 0
for L in A['rim']['layers']:
    for k in range(K):
        if not head_used[k] and L['freq'][k] >= F_RIM and L['amp'][k] > 0: L['amp'][k] *= g; n += 1
    T = L['transient']
    T['modes'] = [[f, d, a * (g if f >= F_RIM else 1.0), p] for f, d, a, p in T['modes']]
    T['pulses'] = [[t, fp, a * (g if fp >= F_RIM else 1.0)] for t, fp, a in T['pulses']]
    T['burst'] = [[pk * (g if lo >= F_RIM else 1.0), tp, d] for (pk, tp, d), (lo, hi) in zip(T['burst'], engine.BURST_BANDS)]
m['fix'] = m.get('fix', '') + f' + rim shot steel part {g_db:+.0f} dB above {F_RIM:.0f} Hz (rim_level.py)'
json.dump(m, open(dst, 'w')); print(dst.split('/')[-2], dst.split('/')[-1][:22], 'slots scaled (all layers)', n)
