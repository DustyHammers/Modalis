import sys, numpy as np, soundfile as sf
from scipy.signal import resample_poly
for p in sys.argv[1:]:
    y, sr = sf.read(p); y = y.mean(1) if y.ndim > 1 else y
    if sr != 44100: y = resample_poly(y, 147, 160) if sr == 48000 else y; sr = 44100
    a = np.abs(y); th = 0.05 * a.max(); i0 = int(np.argmax(a > th)); i0 = max(0, i0 - int(.001 * sr))
    x = y[i0:i0 + int(.016 * sr)]; n = int(.0015 * sr)
    e = np.sqrt(np.convolve(x ** 2, np.ones(n) / n, 'same')); edb = 20 * np.log10(e / e.max() + 1e-9)
    print(p.split('/')[-1][:24].ljust(24), ' '.join('%4.0f' % edb[int(k * sr / 1000)] for k in range(16)))
