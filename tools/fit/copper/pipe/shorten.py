"""Shorter rim shots and cross sticks (Kris, 2026-12-11: "rimshots and cross sticks are ringing too much").
Per octave band (250 Hz .. 4 kHz; below 177 Hz as 250, above 5.7 kHz as 4 kHz) the articulation's ring to
-40 dB is measured through the engine on its hardest layer and brought to a target by scaling the decay
rates of its slots and noise bands in that octave (only ever faster); the same factors go to every layer of
that articulation. Heads untouched.
Options (targets in seconds to -40 dB per octave):
  A  rim shot: no longer than its recording in any octave; cross stick: that x Snare 1's cross stick / rim
     shot ring ratio per octave
  B  rim shot: A x 0.65; cross stick: Snare 1's cross stick's own ring
  C  rim shot: Snare 1's rim shot's ring; cross stick: Snare 1's cross stick x 0.8
Usage: shorten.py <option> <model in> <model out> <rim recording>"""
import sys, json, copy, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); sys.path.insert(0, '/home/claude/work')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import butter, sosfiltfilt
import os; TMP = f'/tmp/cu/sh_{os.getpid()}.json'
OCT = [250, 500, 1000, 2000, 4000]; SOS = [butter(3, [f / 1.414, f * 1.414], 'band', fs=SR, output='sos') for f in OCT]
S1 = {'rim': [0.21, 0.35, 0.38, 0.26, 0.29], 'side': [0.15, 0.16, 0.25, 0.16, 0.13]}   # Snare 1 at v 1 (tools/ringtime.py)
def t40(z):
    env = np.sqrt(np.convolve(z ** 2, np.ones(441) / 441, 'same')); db = 20 * np.log10(env / env.max() + 1e-12); pk = np.argmax(db)
    b = np.where(db[pk:] < -40)[0]; return (b[0] if len(b) else len(db) - pk) / SR
def rings(y): return np.array([t40(sosfiltfilt(s, y)) for s in SOS])
def oct_of(f): return int(np.clip(np.round(np.log2(max(f, 1.0) / 250.0)), 0, 4))
def measure(m, art):
    json.dump(m, open(TMP, 'w')); e = ModalDrum(TMP, vel_range_db=0, variation=False); e.strike(1.0, art=art)
    return rings(e.render(int(3 * SR)))
def apply(m, art, k):
    for L in m['articulations'][art]['layers']:
        L['decay'] = [d * k[oct_of(f)] for f, d in zip(L['freq'], L['decay'])]
        for b in L['noise']: b['decay'] = b['decay'] * k[oct_of(np.sqrt(b['lo'] * b['hi']))]
def fit_to(m, art, target):
    tot = np.ones(5)
    for it in range(4):
        r = measure(m, art); k = np.clip(r / target, 1.0, 4.0)
        if np.all(k < 1.03): break
        apply(m, art, k); tot *= k
    return measure(m, art), tot
if __name__ == '__main__':
    opt, src, dst, rimwav = sys.argv[1:5]; m = json.load(open(src))
    x, _ = sf.read(rimwav); rec = rings(x[onset(x):])
    rim0 = measure(m, 'rim')
    rimA = np.minimum(rim0, rec); ratio = np.array(S1['side']) / np.array(S1['rim'])
    tg = {'A': (rimA, rimA * ratio), 'B': (rimA * 0.65, np.array(S1['side'])), 'C': (np.array(S1['rim']), np.array(S1['side']) * 0.8)}[opt]
    out = []
    for art, t in zip(('rim', 'side'), tg):
        before = measure(m, art); after, k = fit_to(m, art, t)
        out.append(f'{art}: ring per octave {" ".join("%.2f" % v for v in before)} -> {" ".join("%.2f" % v for v in after)} s (decay x {" ".join("%.2f" % v for v in k)})')
    m['fix'] = m.get('fix', '') + f' + rim shot and cross stick shortened, option {opt} (tools/shorten.py)'
    json.dump(m, open(dst, 'w')); print(dst.split('/')[-1], 'recording', ' '.join('%.2f' % v for v in rec)); print('   ' + '\n   '.join(out))
