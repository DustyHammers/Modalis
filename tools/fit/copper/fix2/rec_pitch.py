import sys, numpy as np, soundfile as sf
for p in sys.argv[1:]:
    y, sr = sf.read(p); y = y.mean(1) if y.ndim > 1 else y
    a = np.abs(y); i0 = int(np.argmax(a > 0.05 * a.max()))
    out = []
    for lo, hi, a0, b0 in ((140, 330, 0, .15), (140, 330, .15, .6)):
        seg = y[i0 + int(a0 * sr):i0 + int(b0 * sr)]; N = 1 << 18
        X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N)) ** 2; f = np.fft.rfftfreq(N, 1 / sr); m = (f > lo) & (f < hi)
        fs = f[m]; Xs = X[m]; k = np.argmax(Xs)
        # level of the two tones
        def lev(fc): mm = (fs > fc * 0.97) & (fs < fc * 1.03); return 10 * np.log10(Xs[mm].sum() + 1e-30)
        out.append('peak %.1f Hz' % fs[k])
    print(p.split('/')[-1].ljust(24), ' | '.join(out), '| peak dBFS %.1f' % (20 * np.log10(a.max())))
