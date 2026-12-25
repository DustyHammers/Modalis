"""Late narrowband excess: model vs recording spectrum over WIN (5.4 Hz resolution, (L+R)/2), peaks where the model is
louder by > 6 dB, FLO-FHI. Usage: late_peaks.py MODEL DRUM LAYERS(1,3,5) [FLO FHI T0 T1]"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
src, drum, lay = sys.argv[1:4]; FLO, FHI, T0, T1 = [float(q) for q in (sys.argv[4:8] if len(sys.argv) > 7 else (700, 6000, 0.4, 1.2))]
SR = E.SR; W = '/home/claude/work/newdrums'; m = json.load(open(src)); nl = len(m['layers'])
info = json.load(open(f'{W}/layers_info.json'))[drum]['layers']; pk = {q['v']: q['peak_dbfs'] for q in info}
g = [10 ** (((pk[i + 1] - pk[1]) - (-30 * (1 - (1 - i / (nl - 1))) ** 1.3)) / 20) for i in range(nl)]
TMP = '/tmp/_lp_%d.json' % __import__('os').getpid(); json.dump(m, open(TMP, 'w'))
for v in [int(q) for q in lay.split(',')]:
    i = v - 1; t0 = json.load(open(f'{W}/ana/{drum}_v{v}.json'))['t0']
    d = E.ModalDrum(TMP, vel_range_db=0, variation=False); d.strike(1 - i / (nl - 1), 'head'); YL, YR = d.render2(int(1.6 * SR))
    xl, _ = sf.read(f'{W}/wavL/{drum}_v{v}.wav'); xr, _ = sf.read(f'{W}/wavR/{drum}_v{v}.wav')
    a, b = int(T0 * SR), int(T1 * SR); x = ((xl[t0:] + xr[t0:]) / 2)[a:b]; y = ((YL + YR) / 2 / g[i])[a:b]
    N = 8192 * 2; w = np.hanning(len(x)); X = 20 * np.log10(np.abs(np.fft.rfft(x * w, N)) + 1e-12); Y = 20 * np.log10(np.abs(np.fft.rfft(y * w, N)) + 1e-12)
    f = np.fft.rfftfreq(N, 1 / SR); ref = max(X.max(), Y.max())
    s = (f > FLO) & (f < FHI); idx = np.where(s)[0]
    pk_ = [k for k in idx if Y[k] >= Y[k - 1] and Y[k] >= Y[k + 1] and Y[k] - X[k - 3:k + 4].max() > 6 and Y[k] - ref > -70]
    pk_.sort(key=lambda k: -(Y[k] - ref))
    print(f'v{v} {T0}-{T1} s:', '  '.join('%.0f Hz model %.0f rec %.0f' % (f[k], Y[k] - ref, X[k - 3:k + 4].max() - ref) for k in pk_[:8]))
