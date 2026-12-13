"""The derived cross stick's level: its hardest hit's peak 1.2 dB under the head's (it came out louder); every side layer
scaled alike (slots, noise, transient). Usage: side_level.py MODEL.json (in place)"""
import sys, json, os, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
p = sys.argv[1]; M = json.load(open(p))
def peak(art):
    d = E.ModalDrum(p, variation=False); d.strike(1.0, art); return np.abs(d.render(int(.3 * E.SR))).max()
g = 10 ** (-1.2 / 20) * peak('head') / peak('side')
for L in M['articulations']['side']['layers']:
    L['amp'] = [a * g for a in L['amp']]
    for b in L['noise']: b['peak_rms'] *= g
    tr = L['transient']
    for q in tr['pulses']: q[2] *= g
    for q in tr['modes']: q[2] *= g
    for q in tr["burst"]: q[0] *= g   # [peak, t_peak, decay]
json.dump(M, open(p, 'w')); print(os.path.basename(p), 'side x %.2f (%+.1f dB)' % (g, 20 * np.log10(g)))
