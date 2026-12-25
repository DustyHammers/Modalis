"""New drums: measure a model against its recordings, layer by layer (exact layer, velocity range 0, back at the wav's
level). Per layer: one-third-octave band levels (model - recording, dB, L+R) in four windows, the level in each window,
and the main note's pitch over the first 300 ms (both).  Usage: compare.py MODEL DRUM [ART]"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.ndimage import uniform_filter1d
src, drum = sys.argv[1:3]; art = sys.argv[3] if len(sys.argv) > 3 else 'head'; SR = E.SR; W = '/home/claude/work/newdrums'
m = json.load(open(src)); nl = len(m['articulations'][art]['layers'])
info = json.load(open(f'{W}/layers_info.json'))[drum]['layers']; pk = {q['v']: q['peak_dbfs'] for q in info}
g = np.array([10 ** (((pk[i + 1] - pk[1]) - (-30 * (1 - (1 - i / (nl - 1))) ** 1.3)) / 20) for i in range(nl)])
f0 = float(m['f0'])
EDG = [40 * 2 ** (k / 3) for k in range(0, 28)]; EDG = [e for e in EDG if e < 16000]
WIN = [(0, 0.02), (0.02, 0.1), (0.1, 0.5), (0.5, 2.0)]
SOS = [butter(4, [lo, hi], 'band', fs=SR, output='sos') for lo, hi in zip(EDG[:-1], EDG[1:])]
def bands(y):
    out = np.zeros((len(WIN), len(SOS)))
    for k, s in enumerate(SOS):
        z = sosfiltfilt(s, y)
        for w, (a, b) in enumerate(WIN): seg = z[int(a * SR):int(b * SR)]; out[w, k] = np.sum(seg * seg) + 1e-20
    return out
def pitch(y):
    s = butter(3, [f0 * 0.7, f0 * 1.6], 'band', fs=SR, output='sos'); a = hilbert(sosfiltfilt(s, y[:int(0.6 * SR)]))
    inst = uniform_filter1d(np.diff(np.unwrap(np.angle(a))) * SR / (2 * np.pi), int(SR / f0))
    return [float(inst[int(t * SR)]) for t in (0.01, 0.03, 0.06, 0.1, 0.2, 0.3)]
TMPC = '/tmp/_cmp_%d.json' % __import__('os').getpid(); json.dump(m, open(TMPC, 'w'))
print(drum, art, 'bands', ' '.join('%d' % e for e in EDG[:-1]))
for i in range(nl):
    v = i + 1; t0 = json.load(open(f'{W}/ana/{drum}_v{v}.json'))['t0']
    d = E.ModalDrum(TMPC, vel_range_db=0, restrike_damp=True, variation=False)
    d.strike(1 - i / (nl - 1), art); YL, YR = d.render2(int(2.2 * SR))
    xl, _ = sf.read(f'{W}/wavL/{drum}_v{v}.wav'); xr, _ = sf.read(f'{W}/wavR/{drum}_v{v}.wav')
    n = min(len(xl) - t0, int(2.0 * SR)); x = (xl[t0:t0 + n] + xr[t0:t0 + n]) / 2; y = (YL[:n] + YR[:n]) / 2 / g[i]
    Bx, By = bands(x), bands(y)
    print(f'v{v}')
    for w, (a, b) in enumerate(WIN):
        tot = 10 * np.log10(By[w].sum() / Bx[w].sum())
        print('  %4d-%4d ms tot %+5.1f |' % (a * 1000, b * 1000, tot), ' '.join('%+3.0f' % q for q in 10 * np.log10(By[w] / Bx[w])))
    print('  pitch rec', ' '.join('%.1f' % p for p in pitch(x)), '| model', ' '.join('%.1f' % p for p in pitch(y)))
