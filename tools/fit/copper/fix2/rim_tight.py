"""Rim shot onset options for the copper models (rim articulation, every layer; side follows when --side).
 A: the click's polarity turned so it adds to the ring at the strike (pulses and contact modes x -1)
 B: the rim shot started at its main hit: every part advanced by DT ms (modes amp x e^(-d DT), phase + w DT;
    noise t_peak - DT; pulses and contact modes moved, those before 0 dropped; burst moved)
 C: the click's pulses drawn together round the strongest (spread x 0.3), polarity as A"""
import sys, json, copy, math
def flip(tr):
    for p in tr['pulses']: p[2] = -p[2]
    for m in tr['modes']: m[3] = m[3] + math.pi
def advance(L, dt):
    w = [2 * math.pi * f for f in L['freq']]
    L['amp'] = [a * math.exp(-d * dt) for a, d in zip(L['amp'], L['decay'])]
    L['phase'] = [ph + wi * dt for ph, wi in zip(L['phase'], w)]
    for b in L['noise']: b['t_peak'] = max(0.0, b['t_peak'] - dt)
    tr = L['transient']
    tr['pulses'] = [[p[0] - dt, p[1], p[2]] for p in tr['pulses'] if p[0] - dt >= 0]
    tr['modes'] = [[m[0], m[1], m[2] * math.exp(-m[1] * dt), m[3] + 2 * math.pi * m[0] * dt] for m in tr['modes']]
    tr['burst'] = [[max(0.0, b[0] - dt)] + b[1:] for b in tr['burst']]
def tighten(tr, c=0.3):
    if not tr['pulses']: return
    s = max(tr['pulses'], key=lambda p: abs(p[2]))[0]
    for p in tr['pulses']: p[0] = max(0.0, s + (p[0] - s) * c)
def apply(M, opt, dt_ms=2.5, arts=('rim',)):
    M = copy.deepcopy(M)
    for art in arts:
        for L in M['articulations'][art]['layers']:
            if opt in ('A', 'C'): flip(L['transient'])
            if opt == 'C': tighten(L['transient'])
            if opt == 'B': advance(L, dt_ms / 1000)
    return M
if __name__ == '__main__':
    src, opt, out = sys.argv[1:4]
    json.dump(apply(json.load(open(src)), opt), open(out, 'w'))
