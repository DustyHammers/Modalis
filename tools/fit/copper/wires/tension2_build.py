"""Build the t -> s spacing: render hits along s, measure the sound's change, re-space; print where the current sits."""
import sys, json, tempfile, numpy as np
sys.path.insert(0, '/home/claude/work/copper/wires/tools'); import tension2 as T2
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt
ON = json.load(open('/home/claude/work/copper/med/v3e/models/SNRE_CM1_copperM_on_shared.json'))
OFF = json.load(open('/home/claude/work/copper/med/v3e/models/SNRE_CM2_copperM_off_shared.json'))
As = T2.anchors(ON, OFF); SR = E.SR
CENT = [200 * 2 ** (k / 3) for k in range(0, 18)]; WIN = [(0, 0.03), (0.03, 0.1), (0.1, 0.2), (0.2, 0.4)]
SOS = [butter(2, [c * 2 ** -(1 / 6), min(c * 2 ** (1 / 6), 0.45 * SR)], 'bandpass', fs=SR, output='sos') for c in CENT]
def feat(M):
    p = tempfile.mktemp(suffix='.json'); json.dump(M, open(p, 'w')); out = []
    for vel in (1.0, 0.55):
        d = E.ModalDrum(p, variation=False); d.strike(vel, 'head'); s = d.render(int(0.4 * SR))
        for sos in SOS:
            y = sosfiltfilt(sos, s) ** 2
            out += [10 * np.log10(y[int(a * SR):int(b * SR)].mean() + 1e-20) for a, b in WIN]
    return np.array(out)
S = np.linspace(0, 1, 25); Fs = [feat(T2.at_s(As, s)) for s in S]
def dist(a, b):
    w = 10 ** ((np.maximum(a, b) - np.maximum(a, b).max()) / 20)   # loudness weight: louder bands count more
    return float(np.sum(w * np.abs(a - b)) / np.sum(w))
step = np.array([dist(Fs[i + 1], Fs[i]) for i in range(len(S) - 1)])
cum = np.concatenate([[0], np.cumsum(step)])
# the anchors at fixed knob places (Kris, 2026-12-13: the wires fade only near the loose end); even steps within each stretch
tt = cum / cum[-1]
json.dump(dict(t=tt.tolist(), s=S.tolist()), open(sys.argv[1], 'w'))
print('sound change per s step (dB):', ' '.join(f'{x:.2f}' for x in step))
print('the current model sits at t = %.3f, the loose anchor at t = %.3f' % (float(np.interp(T2.SPOS[1], S, tt)), float(np.interp(T2.SPOS[2], S, tt))))
