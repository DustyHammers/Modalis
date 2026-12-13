"""Band levels at 0.08/0.15/0.25/0.4 s, model layer vs its take, two models (before / after)."""
import sys, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt
a, b, prefix, nl = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]); ART = sys.argv[5] if len(sys.argv) > 5 else 'head'
bands = {'150-300': (150, 300), '300-600': (300, 600), '600-1k': (600, 1000), '1-2k': (1000, 2000), '2-5k': (2000, 5000)}
times = [0.04, 0.08, 0.15, 0.25, 0.4]
def onset(x): return max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22)
def env(x, lo, hi, win=0.01):
    y = sosfiltfilt(butter(4, [lo, hi], 'bandpass', fs=44100, output='sos'), x); n = int(win * 44100); k = len(y) // n
    return 10 * np.log10(np.mean(y[:k * n].reshape(k, n) ** 2, axis=1) + 1e-20)
def lv(x):
    x = x[onset(x):]; r = env(x, 150, 300).max()
    return {k: [env(x, *bb)[min(int(t / 0.01), len(x) // 441 - 1)] - r for t in times] for k, bb in bands.items()}
tot = {'before': 0, 'after': 0}
for i in range(nl):
    x, _ = sf.read(f'{prefix}_v{i + 1}.wav'); T = lv(x if x.ndim == 1 else x[:, 0]); vel = 1 - i / max(1, nl - 1)
    R = {}
    for tag, m in (('before', a), ('after', b)):
        d = E.ModalDrum(m, variation=False); d.strike(vel, ART); R[tag] = lv(d.render(44100))
    print(f'layer {i + 1} (model minus take, dB, at {times} s)')
    for k in bands:
        e = {tag: np.array(R[tag][k]) - np.array(T[k]) for tag in R}
        for tag in e: tot[tag] += float(np.mean(np.abs(e[tag][1:])))
        print(f'  {k:8s} before' + ''.join(f'{v:6.1f}' for v in e['before']) + '   after' + ''.join(f'{v:6.1f}' for v in e['after']))
print('mean |error| 0.08-0.4 s:', {k: round(v / (nl * len(bands)), 2) for k, v in tot.items()})
