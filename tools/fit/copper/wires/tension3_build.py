"""The t -> s table for tension3: hits rendered along s, the sound's change between neighbours (band levels in time
windows, mean |dB|, hardest and medium head hits), t = the change so far / all of it (even steps)."""
import sys, json, tempfile, numpy as np
sys.path.insert(0, '/home/claude/work/copper/wires/tools'); import tension3 as T3
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt
ON = json.load(open(sys.argv[1])); OFF = json.load(open(sys.argv[2])); SR = E.SR
CENT = [200 * 2 ** (k / 3) for k in range(0, 18)]; WIN = [(0, 0.03), (0.03, 0.1), (0.1, 0.2), (0.2, 0.4)]
SOS = [butter(2, [c * 2 ** -(1 / 6), min(c * 2 ** (1 / 6), 0.45 * SR)], 'bandpass', fs=SR, output='sos') for c in CENT]
def feat(M):
    p = tempfile.mktemp(suffix='.json'); json.dump(M, open(p, 'w')); o = []
    for vel in (1.0, 0.55):
        d = E.ModalDrum(p, variation=False); d.strike(vel, 'head'); s = d.render(int(0.4 * SR))
        for sos in SOS:
            y = sosfiltfilt(sos, s) ** 2; o += [10 * np.log10(y[int(a * SR):int(b * SR)].mean() + 1e-20) for a, b in WIN]
    return np.array(o)
S = np.linspace(0, 1, 25); Fs = [feat(T3.at_s(ON, OFF, s)) for s in S]
step = np.array([np.mean(np.abs(Fs[i + 1] - Fs[i])) for i in range(len(S) - 1)])
cum = np.concatenate([[0], np.cumsum(step)]); tt = cum / cum[-1]
json.dump(dict(t=[round(float(x), 6) for x in tt], s=S.tolist()), open(sys.argv[3], 'w'))
print('change per step:', ' '.join(f'{x:.2f}' for x in step)); print('the fitted model (s 0.5) at t = %.4f' % float(np.interp(0.5, S, tt)))
print('t table:', ', '.join(f'{x:.6f}' for x in tt))
