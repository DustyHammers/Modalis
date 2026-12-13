import sys, numpy as np, soundfile as sf
def pitch(y, sr, a, b, lo=140, hi=330):
    seg = y[int(a * sr):int(b * sr)]; N = 1 << 18
    X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N)) ** 2; f = np.fft.rfftfreq(N, 1 / sr); m = (f > lo) & (f < hi)
    return f[m][np.argmax(X[m])]
def main_mode(y, sr):
    # the strongest tone 140-330 Hz over 0.15-0.6 s (after the attack)
    return pitch(y, sr, .15, .6)
for p in sys.argv[1:]:
    info = sf.info(p); y, sr = sf.read(p); y = y.mean(1) if y.ndim > 1 else y
    a = np.abs(y); i0 = int(np.argmax(a > 0.05 * a.max())); y = y[i0:]
    print('%-22s %d Hz %d ch %s %.2f s | peak %6.1f dBFS | early %.1f Hz, later %.1f Hz' % (
        p.split('/')[-1], info.samplerate, info.channels, info.subtype, info.duration,
        20 * np.log10(a.max()), pitch(y, sr, 0, .15), main_mode(y, sr)))
