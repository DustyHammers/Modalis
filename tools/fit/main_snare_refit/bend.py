"""Fundamental (150-230 Hz peak, zero-padded FFT) in early and later windows of each take: does the pitch bend?"""
import sys, numpy as np, soundfile as sf
for f in sys.argv[1:]:
    x, sr = sf.read(f); out = []
    for a, b in ((0.01, 0.08), (0.08, 0.2), (0.3, 0.8)):
        s = x[int(a*sr):int(b*sr)]; S = np.abs(np.fft.rfft(s*np.hanning(len(s)), 1 << 18)); fr = np.fft.rfftfreq(1 << 18, 1/sr)
        k = (fr > 150) & (fr < 230); out.append('%.1f' % fr[k][np.argmax(S[k])])
    print(f.split('/')[-1], out)
