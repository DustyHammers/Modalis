"""Measure strike position on a model (velocity 0.8, variation off): the 1-3 kHz and 3-10 kHz level against the default
hit at 0.6 / 0.8 / 0.95, the image (L/R level difference), the main note's 40 dB fall time; and the default hit, rim shot
and cross stick against the model without edge data (OLD). Usage: edge_measure.py NEW OLD"""
import sys, json, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt
new, old = sys.argv[1:3]; SR = E.SR
def hit(p, pos, art='head', vel=0.8):
    d = E.ModalDrum(p, variation=False); d.strike_pos = pos; d.strike(vel, art); return d.render2(int(2.5 * SR))
def band(y, lo, hi): return 10 * np.log10(np.sum(sosfiltfilt(butter(4, [lo, hi], 'band', fs=SR, output='sos'), y) ** 2))
f0 = json.load(open(new))['f0']
def t40(y):
    z = sosfiltfilt(butter(2, [f0 * 0.9, f0 * 1.12], 'band', fs=SR, output='sos'), y); e = np.abs(z); fr = 441
    env = 20 * np.log10(np.sqrt(np.mean(e[:len(e) // fr * fr].reshape(-1, fr) ** 2, 1)) + 1e-12); pk = env.max()
    return np.argmax(env < pk - 40) * fr / SR
L0, R0 = hit(new, 0.35); Lo, Ro = hit(old, 0.35)
print('default hit vs old: %.1f dB' % (20 * np.log10(np.abs(np.r_[L0 - Lo, R0 - Ro]).max() / np.abs(Lo).max() + 1e-30)))
for art in ('rim', 'side'):
    a, b = hit(new, 0.35, art); c, d = hit(old, 0.35, art)
    print(art, 'vs old: %.1f dB' % (20 * np.log10(np.abs(np.r_[a - c, b - d]).max() / np.abs(c).max() + 1e-30)))
m0 = (L0 + R0) / 2
print('pos   1-3k   3-10k  image(L-R dB)  main T40 s')
for pos in (0.35, 0.6, 0.8, 0.95):
    L, R = hit(new, pos); m = (L + R) / 2
    print('%.2f %+5.1f %+6.1f   %+5.2f        %.2f' % (pos, band(m, 1000, 3000) - band(m0, 1000, 3000), band(m, 3000, 10000) - band(m0, 3000, 10000),
          10 * np.log10(np.sum(L ** 2) / np.sum(R ** 2)), t40(m)))
