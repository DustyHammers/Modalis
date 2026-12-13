import sys, numpy as np, soundfile as sf
from scipy.signal import resample_poly
SR = 44100
def bal(p):
    x, sr = sf.read(p); y = resample_poly(x[:, 0], 147, 160); a = np.abs(y); i0 = int(np.argmax(a > 0.05*a.max())); y = y[i0:i0+int(.5*SR)]
    X = np.abs(np.fft.rfft(y*np.hanning(len(y))))**2; f = np.fft.rfftfreq(len(y), 1/SR)
    ed = [100, 250, 500, 1000, 2000, 4000, 8000, 16000]
    b = np.array([10*np.log10(X[(f>=a0)&(f<c)].sum()+1e-20) for a0, c in zip(ed[:-1], ed[1:])]); return b - b.max()
names = sys.argv[1::2]; paths = sys.argv[2::2]
B = {n: bal(p) for n, p in zip(names, paths)}
print('octave bands 100..16k, dB re loudest:')
for n in names: print('  %-14s' % n, ' '.join('%6.1f' % q for q in B[n]))
