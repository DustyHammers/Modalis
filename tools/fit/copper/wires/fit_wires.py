"""Fit the wire physics to the wires-on head takes (v1..v4 <- velocity 1, 2/3, 1/3, 0 on the wires-off model):
band levels re the 150-300 Hz peak at several times; the radiation's band gains solved each pass (common to all velocities).
Usage: fit_wires.py OFF_MODEL TAKE_PREFIX OUT.json [evals]"""
import sys, json, time, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/copper/wires/tools'); import wiresim as W
from scipy.signal import butter, sosfiltfilt
from scipy.optimize import minimize
model, prefix, outp = sys.argv[1], sys.argv[2], sys.argv[3]; EV = int(sys.argv[4]) if len(sys.argv) > 4 else 120
SR = 44100; NS = int(0.6 * SR)
BANDS = [(150, 300), (300, 600), (600, 1000), (1000, 2000), (2000, 5000), (5000, 12000)]
WB = np.array([2.0, 1, 1, 1, 1, 1])   # the fundamental's band counts double (its choke)
TIMES = [0.01, 0.02, 0.04, 0.06, 0.08, 0.1, 0.15, 0.25, 0.4]
VELS = [1.0, 2 / 3, 1 / 3, 0.0]
SOS = [butter(4, b, 'bandpass', fs=SR, output='sos') for b in BANDS]
def onset(x): return max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22)
def envs(x):
    out = []
    for s in SOS:
        y = sosfiltfilt(s, x); w = int(0.01 * SR); k = len(y) // w
        out.append(10 * np.log10(np.mean(y[:k * w].reshape(k, w) ** 2, axis=1) + 1e-20))
    return out
def table(x):
    E_ = envs(x); ref = E_[0][:3].max()
    return np.array([[e[min(int(t / 0.01), len(e) - 1)] - ref for t in TIMES] for e in E_])
TK = []
for j in range(4):
    x, _ = sf.read(f'{prefix}_v{j + 1}.wav'); x = x if x.ndim == 1 else x[:, 0]; x = x[onset(x):][:NS]
    x = np.pad(x, (0, NS - len(x))); TK.append((x, table(x)))
NB = len(json.load(open(model))['articulations']['head']['layers'][0]['noise'])
L0 = json.load(open(model))['articulations']['head']['layers'][0]['noise']
def bandE(x, lo, hi, t0=0.03, t1=0.3):
    y = sosfiltfilt(butter(4, [lo, min(hi, 0.45 * SR)], 'bandpass', fs=SR, output='sos'), x)
    return float(np.mean(y[int(t0 * SR):int(t1 * SR)] ** 2))
EXTRA = {}
# (name, log?, start, simplex step); a start file (argv 5) gives the starts it has
SPEC = [('mu', 1, 1.0, 1.0), ('s', 0, 0.05, 0.04), ('fw', 1, 11.0, 0.35), ('zeta', 1, 0.05, 1.0), ('gap', 1, 0.01, 1.0),
        ('lam', 1, 3e-3, 1.5), ('Kc', 1, 1e9, 1.5), ('shape_hf', 0, 0.5, 0.4)]
if len(sys.argv) > 5:
    st = json.load(open(sys.argv[5]))['P']; SPEC = [(n, l, st.get(n, x), d) for n, l, x, d in SPEC]
NAMES = [s_[0] for s_ in SPEC]
def unpack(v):
    return dict(EXTRA, **{n: float(np.exp(x)) if l else float(x) for (n, l, _, _), x in zip(SPEC, v)})
def pack(P):
    return np.array([np.log(P[n]) if l else P[n] for n, l, _, _ in SPEC])
best = [1e9, None, None]
def evaluate(v, final=False):
    P = unpack(v)
    if P['s'] <= 0.005 or P['s'] > 2 or P['mu'] > 12 or P['shape_hf'] < 0 or P['fw'] > 400: return 1e3
    R = []
    for vel in VELS:
        y, pp = W.render(model, vel, P, n=NS, parts=True)
        if not np.all(np.isfinite(y)): return 1e3
        R.append((y - sum(r for r in pp['radb'] if r is not None) * 0, pp))
    # the band gains: each band's radiated energy to fill what the take has beyond the head (both re the body peak)
    g = np.zeros(NB); num = np.zeros(NB); den = np.zeros(NB)
    for (y, pp), (x, T) in zip(R, TK):
        hr = pp['head'] + pp['rest']
        e_ref_m = 10 ** (envs(hr)[0][:3].max() / 10); e_ref_t = 10 ** (envs(x)[0][:3].max() / 10)
        for b in range(NB):
            if pp['radb'][b] is None: continue
            lo, hi = L0[b]['lo'], L0[b]['hi']
            need = bandE(x, lo, hi) / e_ref_t - bandE(hr, lo, hi) / e_ref_m
            num[b] += max(need, 0) * e_ref_m; den[b] += bandE(pp['radb'][b], lo, hi)
    g = np.sqrt(np.divide(num, den, out=np.zeros(NB), where=den > 0))
    err = 0.0; tabs = []
    for (y, pp), (x, T) in zip(R, TK):
        yy = pp['head'] + pp['rest'] + sum(gb * r for gb, r in zip(g, pp['radb']) if r is not None)
        M = table(yy); tabs.append(M); err += float(np.sum(np.abs(M - T) * WB[:, None]) / (WB.sum() * M.shape[1]))
    err /= len(VELS)
    if err < best[0]: best[:] = [err, P, g.tolist()]
    if final: return err, tabs, g
    return err
x0 = pack({n: x for n, _, x, _ in SPEC})
t = time.time(); print('start', round(evaluate(x0), 2), flush=True)
res = minimize(evaluate, x0, method='Nelder-Mead', options=dict(maxfev=EV, xatol=1e-3, fatol=1e-3,
               initial_simplex=[x0] + [x0 + np.eye(len(SPEC))[i] * d for i, (_, _, _, d) in enumerate(SPEC)]))
err, tabs, g = evaluate(pack(best[1]), final=True)
print('done %.0f s, error %.2f dB' % (time.time() - t, err), json.dumps(best[1]))
for j, (M, (x, T)) in enumerate(zip(tabs, TK)):
    print(f'take v{j + 1} (model minus take, dB) at {TIMES}')
    for b, row in zip(BANDS, M - T): print(f'  {b[0]:5d}-{b[1]:5d}' + ''.join(f'{v:6.1f}' for v in row))
json.dump(dict(P=best[1], band_gains=list(map(float, g)), error=err), open(outp, 'w'), indent=1)
