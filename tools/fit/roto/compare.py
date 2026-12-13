"""Band levels (1/3 octave, 100 Hz - 16 kHz) of the engine's hit vs the recording, in time windows."""
import numpy as np, sys
sys.path.insert(0, '/home/claude/tympanis/prototype'); sys.path.insert(0, '/home/claude/work/roto/tools')
import engine as E
from scipy.signal import butter, sosfiltfilt
import fit as F_
SR = 44100
BANDS = [(100 * 2 ** (k / 3), 100 * 2 ** ((k + 1) / 3)) for k in range(22)]
WINS = [(0, .005), (.005, .02), (.02, .08), (.08, .25), (.25, .6)]

def levels(x):
    L = np.zeros((len(BANDS), len(WINS)))
    for i, (lo, hi) in enumerate(BANDS):
        b = sosfiltfilt(butter(3, [lo, min(hi, 20000)], 'band', fs=SR, output='sos'), x)
        for j, (a, c) in enumerate(WINS):
            seg = b[int(a * SR):int(c * SR)]
            L[i, j] = 10 * np.log10(np.mean(seg ** 2) + 1e-14)
    return L

def render(path, vel=1.0, n=None, **kw):
    d = E.ModalDrum(path, variation=False, **kw)
    d.strike(vel)
    return d.render(n or int(0.8 * SR))

if __name__ == '__main__':
    for name in sys.argv[1:]:
        y = np.load('/home/claude/work/roto/src/%s.npy' % name); y = y[F_.onset(y):][:int(0.8 * SR)]
        r = render('/home/claude/work/roto/models/%s.json' % name, n=len(y))
        Ly, Lr = levels(y), levels(r)
        ref = Ly.max()
        audible = Ly > ref - 50       # bands within 50 dB of the loudest
        d = (Lr - Ly)[audible]
        per = [np.median(np.abs((Lr - Ly)[:, j][audible[:, j]])) for j in range(len(WINS))]
        pk = 20 * np.log10(np.max(np.abs(r[:int(0.03 * SR)])) / np.max(np.abs(y[:int(0.03 * SR)])))
        print('%-20s median |dB| %.1f, worst %.1f; per window %s; attack peak %+.1f dB' % (
            name, np.median(np.abs(d)), d[np.argmax(np.abs(d))], ' '.join('%.1f' % p for p in per), pk))
