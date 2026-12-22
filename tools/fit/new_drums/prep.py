"""New drums (2026-12-21): cut Kris's ladder recordings into velocity layers, as the tom redo's were cut.
Each file: 48 kHz stereo, 7 hits softest first about 3 s apart. Each layer runs from 2 ms before its hit's onset to the
next hit's (the last to the file's end); resampled to 44.1 kHz. L and R share one gain (the louder channel's peak at 0 dBFS);
wav/ holds (L + R) / 2 peak-normalised. layers_info.json: each layer's cut and its recorded peak (dBFS, the louder channel).
v1 = the hardest (last) hit.  Usage: python3 -I prep.py IN_DIR OUT_DIR"""
import sys, os, json, numpy as np, soundfile as sf
from scipy.signal import resample_poly
IN, OUT = sys.argv[1:3]
SNR = 'snare_zip/Main Snare/'
FILES = {
    'KICK_980_Kick1': 'kick1.wav',
    'KICK_981_Kick2': 'kick2.wav',
    'TOM_985_GongDrum': 'gong.wav',
    'SNRE_990_MainOn_head': SNR + 'Main Snare Wries On- Head.wav',
    'SNRE_990_MainOn_rim': SNR + 'Main Snare Wries On- Rinshot.wav',
    'SNRE_990_MainOn_side': SNR + 'Main Snare Wries On- Crossstick.wav',
    'SNRE_991_MainOff_head': SNR + 'Main Snare Wries off- Head.wav',
    'SNRE_991_MainOff_rim': SNR + 'Main Snare Wries off- Rimshot.wav',
    'SNRE_991_MainOff_side': SNR + 'Main Snare Wries off- Crossstick.wav',
}
for d in ('wav', 'wavL', 'wavR'): os.makedirs(f'{OUT}/{d}', exist_ok=True)
info_path = f'{OUT}/layers_info.json'
info = json.load(open(info_path)) if os.path.exists(info_path) else {}
for name, fn in FILES.items():
    x, sr = sf.read(f'{IN}/{fn}', always_2d=True); assert sr == 48000 and x.shape[1] == 2, (fn, sr, x.shape)
    a = np.abs(x).max(1)
    # onsets: first sample above 2 % of each hit's own peak, searched around the nominal hit times
    hits = []
    for k in range(7):
        c = int((0.6 + 3 * k) * sr); lo, hi = c - int(0.4 * sr), c + int(0.6 * sr)
        pk = a[lo:hi].max(); on = lo + int(np.argmax(a[lo:hi] > 0.02 * pk)); hits.append(on)
    layers = []; segs = []
    for k, on in enumerate(hits):
        s = on - int(0.002 * sr); e = hits[k + 1] - int(0.002 * sr) if k < 6 else len(x)
        seg = resample_poly(x[s:e], 147, 160, axis=0)       # 48 k -> 44.1 k
        segs.append(seg)
        layers.append({'v': 7 - k, 'start_s': s / sr, 'dur_s': (e - s) / sr,
                       'peak_dbfs': float(20 * np.log10(np.abs(x[on:e]).max()))})
    for k, seg in enumerate(segs):
        v = 7 - k; g = 1.0 / np.abs(seg).max(); L, R = seg[:, 0] * g, seg[:, 1] * g
        M = (L + R) / 2; M = M / np.abs(M).max() * 0.999
        sf.write(f'{OUT}/wav/{name}_v{v}.wav', M, 44100, subtype='FLOAT')
        sf.write(f'{OUT}/wavL/{name}_v{v}.wav', L, 44100, subtype='FLOAT')
        sf.write(f'{OUT}/wavR/{name}_v{v}.wav', R, 44100, subtype='FLOAT')
    info[name] = {'src': fn, 'layers': layers}
    print(name, ' '.join('v%d %.1f dB @%.3f s' % (l['v'], l['peak_dbfs'], l['start_s']) for l in layers), flush=True)
json.dump(info, open(info_path, 'w'), indent=1)
