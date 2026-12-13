"""Copper snare recordings -> 44.1 kHz mono analysis files in the pipeline's naming (v1 the hardest hit, as the ddrum files: the engine plays layer 1 at velocity 1).
The two spaced mics are time-aligned (cross-correlation, first 50 ms) and averaged; mains hum removed
(high-pass 70 Hz, notches 100/150 Hz). Only for fitting: nothing of these files goes into a model."""
import sys, os, numpy as np, soundfile as sf
from scipy.signal import resample_poly, correlate, butter, sosfiltfilt, iirnotch, filtfilt
src, dst = sys.argv[1], sys.argv[2]
MAP = {'SNRE_CU1_copperL_on': ('VK Closed L - V%d.wav', 5), 'SNRE_CU2_copperL_off': ('VK Open L - V%d.wav', 5),
       'SNRE_CU3_copperH_on': ('VK Closed H - V%d.wav', 4), 'SNRE_CU4_copperH_off': ('VK Open H - V%d.wav', 4),
       'RIM_CU1_copperL_on_shot': ('VK Closed L - V6.wav', 1), 'RIM_CU2_copperL_off_shot': ('VK Open L - V6.wav', 1),
       'RIM_CU3_copperH_on_shot': ('VK Closed H - V5.wav', 1),
       'RIM_CU5_copperM_off_shot': ('506b9743-VK_Open_M_-_V6.wav', 1)}   # a medium tuning, wires off (sent 2026-12-12)
def find(name):
    for f in os.listdir(src):
        if f.lower() == name.lower(): return os.path.join(src, f)
    raise SystemExit('missing ' + name)
ONLY = sys.argv[3:]
for out, (pat, n) in MAP.items():
    if ONLY and out not in ONLY: continue
    for v in range(1, n + 1):
        x, sr = sf.read(find(pat % v if '%d' in pat else pat)); L, R = x[:, 0], x[:, 1]
        m = int(0.05 * sr); c = correlate(L[:m], R[:m], 'full'); lags = np.arange(-m + 1, m)
        ok = np.abs(lags) <= int(0.004 * sr); lag = lags[ok][np.argmax(c[ok])]
        R2 = np.roll(R, lag); y = 0.5 * (L + R2)
        y = sosfiltfilt(butter(4, 70, 'high', fs=sr, output='sos'), y)
        for f0 in (100, 150):
            b, a = iirnotch(f0, 30, sr); y = filtfilt(b, a, y)
        y = resample_poly(y, 147, 160)
        y = y / np.abs(y).max() * 0.98
        name = f"{out}_v{n + 1 - v}.wav"; sf.write(os.path.join(dst, name), y.astype(np.float32), 44100, subtype='FLOAT')
        print(name, 'lag', lag, 'len %.2f s' % (len(y) / 44100))
