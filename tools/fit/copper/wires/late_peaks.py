"""What rings late: spectral peaks of the take and of the model render, 150-500 ms after the hit, 100-1500 Hz."""
import sys, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import find_peaks
mpath, takef, vel = sys.argv[1], sys.argv[2], float(sys.argv[3])
def onset(x): return max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22)
def peaks(x, sr, t0=0.15, t1=0.5):
    x = x[onset(x):]; s = x[int(t0 * sr):int(t1 * sr)]; n = 1 << 16
    S = 20 * np.log10(np.abs(np.fft.rfft(s * np.hanning(len(s)), n)) + 1e-12); f = np.fft.rfftfreq(n, 1 / sr)
    m = (f > 100) & (f < 1500); p, _ = find_peaks(S[m], distance=40); o = p[np.argsort(-S[m][p])[:10]]
    return sorted((round(f[m][k], 1), round(S[m][k], 1)) for k in o)
x, sr = sf.read(takef); x = x if x.ndim == 1 else x[:, 0]
d = E.ModalDrum(mpath, variation=False); d.strike(vel, 'head'); y = d.render(int(0.8 * E.SR))
g = 20 * np.log10(np.abs(x).max() / np.abs(y).max())
print('TAKE ', peaks(x, sr)); print('MODEL', [(f, round(l + g, 1)) for f, l in peaks(y, E.SR)])
