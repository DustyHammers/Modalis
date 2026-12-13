"""Long tones in the medium takes: spectral peaks 0.8-1.4 s after the hit (100-1500 Hz), dB re the hit's first 50 ms."""
import sys, glob, numpy as np, soundfile as sf
from scipy.signal import find_peaks
for f in sys.argv[1:]:
    x, sr = sf.read(f); x = x if x.ndim == 1 else x[:, 0]
    o = max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22); x = x[o:]
    if len(x) < int(1.4 * sr): print(f.split('/')[-1], 'short', len(x) / sr); continue
    n = 1 << 17; w = lambda s: s * np.hanning(len(s))
    S0 = 20 * np.log10(np.abs(np.fft.rfft(w(x[:int(0.05 * sr)]), n)).max() + 1e-12)
    s = x[int(0.8 * sr):int(1.4 * sr)]; S = 20 * np.log10(np.abs(np.fft.rfft(w(s), n)) + 1e-12) - S0 + 20 * np.log10(0.05 / 0.6)
    fr = np.fft.rfftfreq(n, 1 / sr); m = (fr > 100) & (fr < 1500); p, _ = find_peaks(S[m], distance=20); top = sorted(p[np.argsort(-S[m][p])[:8]], key=lambda k: -S[m][k])
    floor = np.median(S[m])
    print(f.split('/')[-1], '| peaks 0.8-1.4 s:', ', '.join(f'{fr[m][k]:.0f} ({S[m][k]:.0f})' for k in top), f'| median {floor:.0f}')
    for t in (138, 160, 225, 259, 330, 379, 454, 522):
        b = (fr > t * 0.99) & (fr < t * 1.01)
    print('    at the shell model\'s low rings 138/160/225/259/330 Hz:', ' '.join(f'{S[(fr > t*0.99) & (fr < t*1.01)].max():.0f}' for t in (138, 160, 225, 259, 330)))
