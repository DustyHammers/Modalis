"""Band envelopes of the copper medium takes: the body (head's low modes) against the wires (2-10 kHz), on vs off."""
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
wav = sys.argv[1]
def env(x, sr, lo, hi, win=0.005):
    sos = butter(4, [lo, hi], 'bandpass', fs=sr, output='sos'); y = sosfiltfilt(sos, x)
    n = int(win * sr); k = len(y) // n
    return 10 * np.log10(np.mean(y[:k * n].reshape(k, n) ** 2, axis=1) + 1e-20)
bands = {'body 150-300': (150, 300), 'mid 300-1k': (300, 1000), '1-2k': (1000, 2000), 'wire 2-5k': (2000, 5000), 'wire 5-12k': (5000, 12000)}
times = [0.005, 0.01, 0.02, 0.04, 0.08, 0.15, 0.25, 0.4, 0.6]
for tag, vs in (('on', ['v1', 'v2', 'v3', 'v4']), ('off', ['v1', 'v2', 'v3', 'v4', 'v5'])):
    for v in vs:
        f = f"{wav}/SNRE_CM{1 if tag=='on' else 2}_copperM_{tag}_{v}.wav"
        x, sr = sf.read(f); x = x if x.ndim == 1 else x[:, 0]
        print(f'\n{tag} {v}  peak {20*np.log10(np.max(np.abs(x))):.1f} dBFS   (dB per band at t, re body peak; slope dB/100ms over 40-250 ms)')
        E = {k: env(x, sr, *b) for k, b in bands.items()}
        ref = E['body 150-300'].max()
        for k, e in E.items():
            idx = [min(int(t / 0.005), len(e) - 1) for t in times]
            a, b = int(0.04 / 0.005), min(int(0.25 / 0.005), len(e) - 1)
            sl = np.polyfit(np.arange(a, b) * 0.005, e[a:b], 1)[0] / 10
            fl = np.median(e[-20:]) - ref
            print(f'  {k:13s}' + ''.join(f'{e[i]-ref:7.1f}' for i in idx) + f'   slope {sl:6.1f}  floor {fl:6.1f}')
print('times (s):', times)
