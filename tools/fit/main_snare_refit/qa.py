"""Per hit of each ladder: peak dB, the early pitch (150-400 Hz strongest, 10-80 ms), body (150-600 Hz) envelope peak time
re the broadband peak (ms), ring to -40 dB (s)."""
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
VELS = (127, 110, 90, 70, 50, 30)
for f in sys.argv[1:]:
    y, sr = sf.read(f); gap = 1.2 if '_head_' in f else 1.4 if 'rimshot' in f else 1.0
    bod = sosfiltfilt(butter(3, [150, 600], 'band', fs=sr, output='sos'), y); row = []
    for i in range(len(VELS)):
        a = int((0.3 + gap * i) * sr); s = y[a:a + int(gap * sr)]; b = bod[a:a + int(gap * sr)]
        pk = np.abs(s).max(); w = s[int(.01 * sr):int(.08 * sr)]
        S = np.abs(np.fft.rfft(w * np.hanning(len(w)), 1 << 17)); fr = np.fft.rfftfreq(1 << 17, 1 / sr); k = (fr > 150) & (fr < 400)
        n = int(.002 * sr); e = np.sqrt(np.convolve(s ** 2, np.ones(n) / n, 'same')); ring = np.where(e > pk * .01)[0][-1] / sr
        row.append('%5.1f %3.0fHz %4.1fms %.2fs' % (20 * np.log10(pk), fr[k][np.argmax(S[k])], (np.argmax(np.abs(b)) - np.argmax(np.abs(s))) / sr * 1000, ring))
    print(f.split('/')[-1][10:-4].ljust(28), ' | '.join(row))
