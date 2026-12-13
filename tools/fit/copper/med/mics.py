import sys, os, numpy as np, soundfile as sf
from scipy.signal import correlate
for p in sys.argv[1:]:
    x, sr = sf.read(p); L, R = x[:, 0], x[:, 1]
    a = np.abs(L) + np.abs(R); i0 = int(np.argmax(a > 0.05 * a.max()))
    def rms(s, a0, b0): s = s[i0 + int(a0 * sr):i0 + int(b0 * sr)]; return 10 * np.log10(np.mean(s ** 2) + 1e-20)
    # onset per mic: first sample above 10 % of its own peak
    oL = np.argmax(np.abs(L) > 0.1 * np.abs(L).max()); oR = np.argmax(np.abs(R) > 0.1 * np.abs(R).max())
    m = int(0.05 * sr); c = correlate(L[i0:i0 + m], R[i0:i0 + m], 'full'); lags = np.arange(-m + 1, m)
    ok = np.abs(lags) <= int(0.004 * sr); lag = lags[ok][np.argmax(c[ok])]; cn = c[ok].max() / np.sqrt(np.sum(L[i0:i0+m]**2) * np.sum(R[i0:i0+m]**2))
    print('%-22s L-R level %+.1f dB (0-50 ms) %+.1f dB (0.2-1 s) | onset L %d R %d (R-L %+d) | xcorr lag %+d, peak %.2f' % (
        os.path.basename(p), rms(L, 0, .05) - rms(R, 0, .05), rms(L, .2, 1) - rms(R, .2, 1), oL, oR, oR - oL, lag, cn))
