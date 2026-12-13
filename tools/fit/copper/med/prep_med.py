"""Copper snare recordings (the medium set) -> 44.1 kHz mono analysis files in the pipeline's naming (v1 the hardest hit, as the ddrum files: the engine plays layer 1 at velocity 1).
One mic (left), as recorded (no alignment, no averaging: see below); mains hum removed
(high-pass 70 Hz, notches 100/150 Hz). Only for fitting: nothing of these files goes into a model."""
import sys, os, numpy as np, soundfile as sf
from scipy.signal import resample_poly, correlate, butter, sosfiltfilt, iirnotch, filtfilt
src, dst = sys.argv[1], sys.argv[2]
MAP = {'SNRE_CM1_copperM_on': ('VK Closed M - V%d.wav', 4), 'SNRE_CM2_copperM_off': ('VK Open M - V%d.wav', 5),
       'RIM_CM1_copperM_on_shot': ('VK Closed M - V5.wav', 1), 'RIM_CM2_copperM_off_shot': ('VK Open M - V6.wav', 1)}   # the medium tuning (Kris, 2026-12-12)   # a medium tuning, wires off (sent 2026-12-12)
def find(name):
    for f in os.listdir(src):
        if f.lower() == name.lower(): return os.path.join(src, f)
    raise SystemExit('missing ' + name)
ONLY = sys.argv[3:]
for out, (pat, n) in MAP.items():
    if ONLY and out not in ONLY: continue
    for v in range(1, n + 1):
        x, sr = sf.read(find(pat % v if '%d' in pat else pat))
        # one mic (left), unshifted: the spaced pair's direct sound arrives together, but their rings differ, so the
        # cross-correlation lag (about 1 ms) comb-filtered the average (every earlier copper fit was made that way)
        y = x[:, 0].copy(); lag = 0
        y = sosfiltfilt(butter(4, 70, 'high', fs=sr, output='sos'), y)
        for f0 in (100, 150):
            b, a = iirnotch(f0, 30, sr); y = filtfilt(b, a, y)
        y = resample_poly(y, 147, 160)
        # every take starts 0.5 ms before its main hit (10 % of its peak), so the layers line up: the wires-on heads have a
        # small hit 2-6 ms before it (fitted, a crack then the body: Kris, "a double onset"), and the takes' main hits sat
        # 1-4 ms apart, which the engine's layer blend played as two onsets between the layers (round 7d)
        i10 = int(np.argmax(np.abs(y) > 0.1 * np.abs(y).max())); y = y[max(0, i10 - int(0.0005 * 44100)):]
        y = y / np.abs(y).max() * 0.98
        name = f"{out}_v{n + 1 - v}.wav"; sf.write(os.path.join(dst, name), y.astype(np.float32), 44100, subtype='FLOAT')
        print(name, 'lag', lag, 'len %.2f s' % (len(y) / 44100))
