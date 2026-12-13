"""The medium model retuned to LOW (-3.14 st) and HIGH (+1.57 st) against those recordings (wires off, hardest head)."""
import sys, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import resample_poly
SR = E.SR
def tones(y):
    seg = y[:int(.6*SR)]; N = 1 << 18
    X = np.abs(np.fft.rfft(seg*np.hanning(len(seg)), N))**2; f = np.fft.rfftfreq(N, 1/SR)
    m = (f > 150) & (f < 400); idx = np.argsort(X[m])[::-1]; fs = f[m]
    pk = []
    for i in idx:
        if all(abs(fs[i]-q) > 12 for q in pk): pk.append(fs[i])
        if len(pk) == 2: break
    ed = [100, 250, 500, 1000, 2000, 4000, 8000, 16000]; seg = y[:int(.5*SR)]
    Xb = np.abs(np.fft.rfft(seg*np.hanning(len(seg))))**2; fb = np.fft.rfftfreq(len(seg), 1/SR)
    b = np.array([10*np.log10(Xb[(fb>=a)&(fb<c)].sum()+1e-20) for a, c in zip(ed[:-1], ed[1:])])
    return sorted(pk), b - b.max()
def rec(p):
    x, sr = sf.read(p); y = x[:, 0]; y = resample_poly(y, 147, 160); a = np.abs(y); i0 = int(np.argmax(a > 0.05*a.max())); return y[i0:]
var, lo_p, hi_p = sys.argv[1], sys.argv[2], sys.argv[3]
for lab, st, p in (('LOW', -3.14, lo_p), ('HIGH', 1.57, hi_p)):
    d = E.ModalDrum(f'{var}/models/SNRE_CM2_copperM_off_shared.json', variation=False, tune_semi=st); d.strike(1.0, 'head'); y = d.render(int(.8*SR))
    pm, bm = tones(y); pr, br = tones(rec(p))
    print('%-4s %+.2f st: model tones %s Hz, recording %s Hz' % (lab, st, ' / '.join('%.0f' % q for q in pm), ' / '.join('%.0f' % q for q in pr)))
    print('      octave bands 100 Hz..16 kHz re loudest, model - recording:', ' '.join('%+5.1f' % q for q in bm - br))
