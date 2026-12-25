"""Track narrowband levels (5.4 Hz bins, +-1 bin) at given frequencies, model vs recording, per layer:
level at 0.1/0.3/0.6/1.0/1.5 s (dB re the layer's peak bin) and the decay rate over 0.15-1.5 s above the floor.
Usage: track.py MODEL DRUM ART F1,F2,..."""
import sys, json, numpy as np, soundfile as sf
from scipy.signal import stft
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
src, drum, art, fl = sys.argv[1:5]; FS = [float(q) for q in fl.split(',')]
SR = E.SR; W = '/home/claude/work/newdrums'; m = json.load(open(src)); nl = len(m['articulations'][art]['layers'])
info = json.load(open(f'{W}/layers_info.json'))[drum]['layers']; pk = {q['v']: q['peak_dbfs'] for q in info}
g = [10 ** (((pk[i + 1] - pk[1]) - (-30 * (1 - (1 - i / (nl - 1))) ** 1.3)) / 20) for i in range(nl)]
TMP = '/tmp/_tr_%d.json' % __import__('os').getpid(); json.dump(m, open(TMP, 'w')); NP = 8192
def spec(y): f, t, Z = stft(y, SR, nperseg=NP, noverlap=NP - 512); return t, 20 * np.log10(np.abs(Z) + 1e-12)
def rate(t, L, fl):
    s = (t > 0.15) & (t < 1.5) & (L > fl + 8)
    return -np.polyfit(t[s], L[s], 1)[0] if s.sum() > 5 else float('nan')
for i in range(nl):
    v = i + 1; t0 = json.load(open(f'{W}/ana/{drum}_v{v}.json'))['t0']
    d = E.ModalDrum(TMP, vel_range_db=0, variation=False); d.strike(1 - i / (nl - 1), art); YL, YR = d.render2(int(2.0 * SR))
    xl, _ = sf.read(f'{W}/wavL/{drum}_v{v}.wav'); xr, _ = sf.read(f'{W}/wavR/{drum}_v{v}.wav')
    n = min(len(xl) - t0, len(YL)); x = (xl[t0:t0 + n] + xr[t0:t0 + n]) / 2; y = (YL[:n] + YR[:n]) / 2 / g[i]
    t, X = spec(x); _, Y = spec(y); ref = X.max()
    out = []
    for F in FS:
        b = int(round(F / (SR / NP))); Xm = X[b - 1:b + 2].max(0) - ref; Ym = Y[b - 1:b + 2].max(0) - ref
        fl = np.median(X[b - 1:b + 2, -6:].max(0)) - ref
        at = lambda L: '/'.join('%.0f' % L[np.argmin(abs(t - q))] for q in (0.1, 0.3, 0.6, 1.0, 1.5))
        out.append('%.0f: rec %s (%.0f dB/s) model %s (%.0f dB/s)' % (F, at(Xm), rate(t, Xm, fl), at(Ym), rate(t, Ym, fl)))
    print(f'v{v}  ' + '   '.join(out), flush=True)
