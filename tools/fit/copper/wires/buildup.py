"""Ring build-up: per third octave 250 Hz-3 kHz, how far each band rises after the attack (max over 30-300 ms minus
level at 15 ms) and its level at 300 ms re the hit's peak band, per velocity, for several ladders."""
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
gap = 1.2; files = sys.argv[1:]
cent = [250 * 2 ** (k / 3) for k in range(0, 12)]
for f in files:
    x, sr = sf.read(f); print('\n' + f.split('/')[-1])
    print('  band Hz   ' + ''.join(f'{int(c):>7d}' for c in cent))
    for i, vel in enumerate((127, 110, 90, 70, 50, 30)):
        a = int((0.3 + gap * i) * sr); seg = x[a:a + int(0.6 * sr)]; row = []; ref = None
        for c in cent:
            y = sosfiltfilt(butter(4, [c * 2 ** -(1 / 6), c * 2 ** (1 / 6)], 'bandpass', fs=sr, output='sos'), seg)
            w = int(0.005 * sr); k = len(y) // w; e = 10 * np.log10(np.mean(y[:k * w].reshape(k, w) ** 2, axis=1) + 1e-20)
            row.append(e[6:60].max() - e[3])   # rise after 15 ms
        print(f'  vel {vel:3d}  ' + ''.join(f'{v:7.1f}' for v in row))
