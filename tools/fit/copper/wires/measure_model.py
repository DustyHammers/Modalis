"""The same band envelopes for model renders (prototype engine), hardest and middle hits, against the takes."""
import sys, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt
mdir, wav = sys.argv[1], sys.argv[2]
bands = {'body 150-300': (150, 300), 'mid 300-1k': (300, 1000), '1-2k': (1000, 2000), 'wire 2-5k': (2000, 5000), 'wire 5-12k': (5000, 12000)}
times = [0.005, 0.01, 0.02, 0.04, 0.08, 0.15, 0.25, 0.4, 0.6]
def env(x, sr, lo, hi, win=0.005):
    y = sosfiltfilt(butter(4, [lo, hi], 'bandpass', fs=sr, output='sos'), x); n = int(win * sr); k = len(y) // n
    return 10 * np.log10(np.mean(y[:k * n].reshape(k, n) ** 2, axis=1) + 1e-20)
def onset(x): return max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22)
def table(x, sr, title):
    x = x[onset(x):]; E_ = {k: env(x, sr, *b) for k, b in bands.items()}; ref = E_['body 150-300'].max()
    print('\n' + title)
    for k, e in E_.items():
        idx = [min(int(t / 0.005), len(e) - 1) for t in times]
        print(f'  {k:13s}' + ''.join(f'{e[i]-ref:7.1f}' for i in idx))
for tag, name, take in (('on', 'SNRE_CM1_copperM_on_shared', 'SNRE_CM1_copperM_on'), ('off', 'SNRE_CM2_copperM_off_shared', 'SNRE_CM2_copperM_off')):
    for vel, v in ((127, 'v1'), (80, 'v3')):
        d = E.ModalDrum(f'{mdir}/{name}.json', variation=False); d.strike(vel / 127, 'head')
        y = d.render(int(1.0 * E.SR)); table(y, E.SR, f'MODEL {tag} vel {vel}')
        x, sr = sf.read(f'{wav}/{take}_{v}.wav'); table(x if x.ndim == 1 else x[:, 0], sr, f'TAKE  {tag} {v}')
print('times (s):', times)
