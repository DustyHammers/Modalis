"""The model's render split into parts: modes only, noise only, transient only; band levels over time vs the take."""
import sys, json, copy, os, tempfile, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt
mpath, takef, vel = sys.argv[1], sys.argv[2], float(sys.argv[3])
bands = {'150-300': (150, 300), '300-1k': (300, 1000), '1-2k': (1000, 2000), '2-5k': (2000, 5000), '5-12k': (5000, 12000)}
times = [0.01, 0.04, 0.08, 0.15, 0.25, 0.4, 0.6]
def env(x, lo, hi, sr=44100, win=0.01):
    y = sosfiltfilt(butter(4, [lo, hi], 'bandpass', fs=sr, output='sos'), x); n = int(win * sr); k = len(y) // n
    return 10 * np.log10(np.mean(y[:k * n].reshape(k, n) ** 2, axis=1) + 1e-20)
def onset(x): return max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22)
M = json.load(open(mpath))
def variant(kind):
    m = copy.deepcopy(M)
    for A in m['articulations'].values():
        for L in A['layers']:
            if kind != 'modes': L['amp'] = [0.0] * len(L['amp'])
            if kind != 'noise':
                for b in L['noise']: b['peak_rms'] = 0.0
            if kind != 'transient':
                L['transient'] = {'pulses': [], 'modes': [], 'burst': []}
    p = tempfile.mktemp(suffix='.json'); json.dump(m, open(p, 'w')); return p
def render(p):
    d = E.ModalDrum(p, variation=False); d.strike(vel, 'head'); return d.render(int(0.8 * E.SR))
full = render(mpath); o = onset(full)
x, sr = sf.read(takef); x = x if x.ndim == 1 else x[:, 0]; x = x[onset(x):]
ref_m = env(full[o:], 150, 300).max(); ref_t = env(x, 150, 300).max()
rows = {'TAKE': (x, ref_t), 'model': (full[o:], ref_m)}
for k in ('modes', 'noise', 'transient'):
    try: rows[k] = (render(variant(k))[o:], ref_m)
    except Exception as e: print(k, 'failed', e)
print('times', times)
for bn, (lo, hi) in bands.items():
    print(bn)
    for k, (y, r) in rows.items():
        e = env(y, lo, hi); print(f'   {k:9s}' + ''.join(f'{e[min(int(t/0.01), len(e)-1)] - r:7.1f}' for t in times))
