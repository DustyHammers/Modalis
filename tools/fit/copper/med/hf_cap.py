"""The head's top end rings no longer than the recordings (Kris, 2026-12-12: "the metallic ringing of the modes"): each
slot above 1 kHz decays at least as fast as the recording's octave band does (time to -30 dB of the hardest wires-off
head, rate 3.45 / t30), in every articulation and layer. Only ever faster. Usage: hf_cap.py REC.wav MODEL.json [--noise: the noise bands too] (in place)"""
import sys, json, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
SR = 44100; BANDS = ((1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000))
y, _ = sf.read(sys.argv[1]); a = np.abs(y); y = y[int(np.argmax(a > .03 * a.max())):]
def t30(lo, hi):
    b = sosfiltfilt(butter(4, [lo, min(hi, 20000)], 'bandpass', fs=SR, output='sos'), y); n = int(.01 * SR)
    e = 20 * np.log10(np.sqrt(np.convolve(b ** 2, np.ones(n) / n, 'same')) + 1e-12); i = np.argmax(e); k = np.argmax(e[i:] < e[i] - 30)
    return k / SR
rate = {b: 3.45 / max(t30(*b), 0.02) for b in BANDS}
M = json.load(open(sys.argv[2])); n = 0
for art, A in M['articulations'].items():
    for L in A['layers']:
        for s, f in enumerate(L['freq']):
            for (lo, hi), r in rate.items():
                if lo <= f < hi and L['decay'][s] < r: L['decay'][s] = r; n += 1
NOISE = len(sys.argv) > 3 and sys.argv[3] == '--noise'   # also the noise bands (the wires-off model: no wires to keep)
if NOISE:
    for art, A in M['articulations'].items():
        for L in A['layers']:
            for bnd in L['noise']:
                fc = (bnd['lo'] * bnd['hi']) ** 0.5
                for (lo, hi), r in rate.items():
                    if lo <= fc < hi and bnd['decay'] < r: bnd['decay'] = r; n += 1
M['fix'] = M.get('fix', '') + '; top end capped to the recording (hf_cap.py%s)' % (' --noise' if NOISE else '')
json.dump(M, open(sys.argv[2], 'w'))
print(sys.argv[2].split('/')[-1], 'cap t30 by band:', {f'{lo}': round(3.45 / r, 3) for (lo, hi), r in rate.items()}, n, 'slot decays raised')
