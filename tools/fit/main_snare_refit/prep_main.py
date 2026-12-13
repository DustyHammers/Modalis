"""Main snare refit recordings (6 files, 5 hits each, quietest first) -> 44.1 kHz mono analysis files in the pipeline's
naming (v1 = the hardest hit). Left mic, high-pass 70 Hz (no hum lines in this set). Each hit is cut from 0.5 ms before
10 % of its peak to 2 ms before the next hit's onset. Each take normalised (as the copper's); each hit's
recorded peak re the file's hardest hit goes to levels.json. Only for fitting: nothing of these files goes into a model."""
import sys, os, json, numpy as np, soundfile as sf
from scipy.signal import resample_poly, butter, sosfiltfilt
src, dst = sys.argv[1], sys.argv[2]
MAP = {'SNRE_MS1_main_on': 'Main SN Refit Head Wire On.wav', 'SNRE_MS2_main_off': 'Main Sn Refit Head Wire Off.wav',
       'RIM_MS1_main_on_shot': 'Main SN Rim Refit Wire On.wav', 'RIM_MS2_main_off_shot': 'Main SN Refit Rim Wires Off.wav',
       'SIDE_MS1_main_on': 'Mn Sn Refit Cross -Wire on.wav', 'SIDE_MS2_main_off': 'Main SN Cross Refit Wires Off.wav'}
NOMINAL = (0.0, 0.90, 1.80, 3.02, 4.81)   # the hits' times in every file (inventory); each hit is louder than the last
def onsets(x, sr):
    on = []
    for t in NOMINAL:
        a = max(0, int((t - 0.15) * sr)); b = int((t + 0.25) * sr); w = np.abs(x[a:b])
        on.append(a + int(np.argmax(w > 0.1 * w.max())))   # 10 % of the window's peak (the earlier hit's tail is quieter)
    return on
levels = {}
for out, fn in MAP.items():
    x, sr = sf.read(os.path.join(src, fn), always_2d=True); y = x[:, 0]
    y = sosfiltfilt(butter(4, 70, 'high', fs=sr, output='sos'), y)
    on = onsets(y, sr); assert len(on) == 5, (fn, len(on))
    segs = []
    for j, s in enumerate(on):
        e = on[j + 1] - int(0.002 * sr) if j + 1 < 5 else len(y)
        seg = y[s:e]; i10 = int(np.argmax(np.abs(seg) > 0.1 * np.abs(seg).max()))
        segs.append(y[max(0, s + i10 - int(0.0005 * sr)):e])
    pk = [np.abs(s).max() for s in segs]; top = max(pk); levels[out] = []
    for j, s in enumerate(segs):
        v = 5 - j; z = resample_poly(s, 147, 160); z = z / np.abs(z).max() * 0.98   # each take normalised (as the copper): the plugin's Velocity Range sets the level
        sf.write(os.path.join(dst, f'{out}_v{v}.wav'), z.astype(np.float32), 44100, subtype='FLOAT')
        levels[out].append(round(20 * np.log10(pk[j] / top), 2))
    levels[out] = levels[out][::-1]   # v1..v5
    print(out, 'levels v1..v5 dB', levels[out], 'lengths', ['%.2f' % (len(s) / sr) for s in segs[::-1]])
json.dump(levels, open(os.path.join(dst, 'levels.json'), 'w'), indent=1)
