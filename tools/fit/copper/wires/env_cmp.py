"""The fundamental's envelope (160-280 Hz, Hilbert, re its peak in 30 ms) of the model at several parameter sets vs a take."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/copper/wires/tools'); import wiresim as W
from scipy.signal import butter, sosfiltfilt, hilbert
m = '/home/claude/work/copper/med/v3e/models/SNRE_CM2_copperM_off_shared.json'
TS = [0.01, 0.02, 0.03, 0.04, 0.05, 0.06, 0.07, 0.08, 0.1, 0.12, 0.15, 0.2, 0.3]
def env(x, lo=160, hi=280):
    y = sosfiltfilt(butter(4, [lo, hi], 'bandpass', fs=44100, output='sos'), x); e = np.abs(hilbert(y))
    e = np.convolve(e, np.ones(220) / 220, 'same'); e = 20 * np.log10(e + 1e-12); return e - e[:1323].max()
take, vel = sys.argv[1], float(sys.argv[2])
x, sr = sf.read(f'/home/claude/work/copper/med/wav/{take}.wav'); x = x if x.ndim == 1 else x[:, 0]
x = x[max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22):]
e = env(x); print(f'{"TAKE":44s}' + ''.join(f'{e[int(t * sr)]:6.1f}' for t in TS))
for a in sys.argv[3:]:
    P = json.loads(a); y, pp = W.render(m, vel, dict(P, rad_db=-300), n=int(0.4 * 44100), parts=True)
    if not np.all(np.isfinite(y)): print(a, 'unstable'); continue
    e = env(y); print(f'{a[:44]:44s}' + ''.join(f'{e[int(t * 44100)]:6.1f}' for t in TS))
print('t:', TS)
