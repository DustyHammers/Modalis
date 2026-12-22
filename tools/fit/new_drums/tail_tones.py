"""New drums: find tones above FLO that ring longer in the model than in the recording (exact layer, model at velocity
range 0 brought back to the wav's level, against (L+R)/2). Per layer: the narrowband (5.4 Hz bins) level at each strong
model tone over time, model vs recording, and each one's decay rate fitted over 0.1-1.0 s (dB/s; the recording's
measured where it stays 6 dB over its own floor).  Usage: tail_tones.py MODEL DRUM [ART] [FLO]"""
import sys, json, numpy as np, soundfile as sf
from scipy.signal import stft
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
src, drum = sys.argv[1:3]; art = sys.argv[3] if len(sys.argv) > 3 else 'head'; FLO = float(sys.argv[4]) if len(sys.argv) > 4 else 1000.0
SR = E.SR; W = '/home/claude/work/newdrums'; m = json.load(open(src)); nl = len(m['articulations'][art]['layers'])
info = json.load(open(f'{W}/layers_info.json'))[drum]['layers']; pk = {q['v']: q['peak_dbfs'] for q in info}
g = [10 ** (((pk[i + 1] - pk[1]) - (-30 * (1 - (1 - i / (nl - 1))) ** 1.3)) / 20) for i in range(nl)]
TMP = '/tmp/_tt_%d.json' % __import__('os').getpid(); json.dump(m, open(TMP, 'w'))
NP = 8192
def spec(y):
    f, t, Z = stft(y, SR, nperseg=NP, noverlap=NP - 1024); return f, t, 20 * np.log10(np.abs(Z) + 1e-12)
def rate(t, Lv, floor):
    s = (t > 0.1) & (t < 1.0) & (Lv > floor + 6)
    if s.sum() < 4: return np.nan
    return -np.polyfit(t[s], Lv[s], 1)[0]
for i in range(nl):
    v = i + 1; t0 = json.load(open(f'{W}/ana/{drum}_v{v}.json'))['t0']
    d = E.ModalDrum(TMP, vel_range_db=0, variation=False); d.strike(1 - i / (nl - 1), art); YL, YR = d.render2(int(2.0 * SR))
    xl, _ = sf.read(f'{W}/wavL/{drum}_v{v}.wav'); xr, _ = sf.read(f'{W}/wavR/{drum}_v{v}.wav')
    n = min(len(xl) - t0, len(YL)); x = (xl[t0:t0 + n] + xr[t0:t0 + n]) / 2; y = (YL[:n] + YR[:n]) / 2 / g[i]
    f, t, X = spec(x); _, _, Y = spec(y); floor = np.median(X[:, -10:], 1)
    l = m['articulations'][art]['layers'][i]; F = np.array(l['freq']); A = np.array(l['amp']); D = np.array(l['decay'])
    rows = []
    for k in np.where((F > FLO) & (A > 0) & (D < 40))[0]:
        b = int(round(F[k] / (SR / NP))); b = slice(b - 1, b + 2)
        Ym = Y[b].max(0); Xm = X[b].max(0); fl = floor[b].max()
        w = (t > 0.4) & (t < 1.0); ex = np.mean(Ym[w]) - np.mean(np.maximum(Xm[w], fl))
        if ex > 4: rows.append((F[k], D[k] * 8.686, rate(t, Ym, -200), rate(t, Xm, fl), ex, np.mean(Ym[w]) - np.max(Y[:, (t > 0.4) & (t < 1.0)])))
    rows.sort(key=lambda r: -r[4])
    print(f'v{v}: ' + ('  '.join('%.0f Hz model %.0f dB/s (rec %s) +%.0f dB at 0.4-1 s' % (r[0], r[1], 'n/a' if np.isnan(r[3]) else '%.0f' % r[3], r[4]) for r in rows[:6]) or 'none'))
