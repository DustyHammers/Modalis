"""Tom redo, refit of 2026-12-21: the head-only stereo model and the mono-tuned model from a refitted tom, ready for
build_rim_stereo.py.
 - stereo: the refitted model's head (its 128 head slots, the stereo images of those slots; the rim articulation
   and the hoop slots dropped, to be rebuilt from this head)
 - mono-tuned: the stereo model summed to mono (each slot's amplitude s (uL + uR) / 2; noise bands the power mean of
   L and R / 2; the stick attack L's and R's each at half), then the main pair's tail beating set to what a listener
   hears on the stereo recordings, as mono_tune.py (the weaker pole of the pair scaled until the engine's beating
   equals the L/R-averaged beating of the recording; the repo engine)
Usage: python3 -I finish_models.py ENGINE_DIR WAV_DIR IN.json DRUM OUT_DIR   (WAV_DIR holds wavL/, wavR/)
Writes OUT_DIR/DRUM.json and OUT_DIR/DRUM_monotuned.json (head only)."""
import sys, os, json, copy
import numpy as np, soundfile as sf
sys.path.insert(0, sys.argv[1])
import engine as N
from scipy.signal import butter, sosfiltfilt, hilbert
WAV, src, drum, out = sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5]
SR = N.SR; KH = 128
m = json.load(open(src)); K = len(m['layers'][0]['freq'])
for l in m['layers']:
    assert max(l['amp'][KH:], default=0.0) == 0.0, 'hoop slots sound in a head layer'
    for k, v in list(l.items()):
        if isinstance(v, list) and len(v) == K: l[k] = v[:KH]
m['stereo'] = {'uL': m['stereo']['uL'][:KH], 'uR': m['stereo']['uR'][:KH]}
m.pop('articulations', None); m['K'] = KH
m['fix'] = m.get('fix', '') + ' + head only, for build_rim_stereo.py (finish_models.py)'
os.makedirs(out, exist_ok=True)
json.dump(m, open(f'{out}/{drum}.json', 'w'))

# the mono-tuned version
mm = copy.deepcopy(m); uL = np.array([complex(a, b) for a, b in m['stereo']['uL']]); uR = np.array([complex(a, b) for a, b in m['stereo']['uR']])
for l in mm['layers']:
    z = np.array(l['amp']) * np.exp(1j * np.array(l['phase'])) * (uL + uR) / 2
    l['amp'] = np.abs(z).tolist(); l['phase'] = np.angle(z).tolist()
    nb = []
    for a, b in zip(l['noise'], l['noise_r']):
        assert a['lo'] == b['lo'] and a['hi'] == b['hi']
        c = dict(a); c['peak_rms'] = float(np.sqrt(a['peak_rms'] ** 2 + b['peak_rms'] ** 2) / 2)
        c['decay'] = float((a['decay'] + b['decay']) / 2); c['t_peak'] = float((a['t_peak'] + b['t_peak']) / 2); nb.append(c)
    l['noise'] = nb; del l['noise_r']
    tl, tr = l.get('transient'), l.pop('transient_r', None)
    if tl and tr:
        t = {'modes': [[f, d, a / 2, p] for f, d, a, p in tl.get('modes', []) + tr.get('modes', [])],
             'pulses': [[t0, w, a / 2] for t0, w, a in tl.get('pulses', []) + tr.get('pulses', [])]}
        if tl.get('burst') and tr.get('burst'):
            t['burst'] = [[(a[0] + b[0]) / 2, a[1], a[2]] for a, b in zip(tl['burst'], tr['burst'])]
        l['transient'] = t
del mm['stereo']
def env(x, fm):
    sos = butter(3, [fm * 0.9, fm * 1.12], 'band', fs=SR, output='sos'); return np.abs(hilbert(sosfiltfilt(sos, x))) ** 2
def rip(p):
    e = 10 * np.log10(p + 1e-18); s = e[int(0.5 * SR):int(2.5 * SR)]; t = np.arange(len(s)); return float(np.std(s - np.polyval(np.polyfit(t, s, 2), t)))
def onset(x): return int(np.argmax(np.abs(x) > 0.02 * np.max(np.abs(x))))
nl = len(mm['layers']); tmp = f'/tmp/_fin_{drum}.json'; rep = []
for i, l in enumerate(mm['layers']):
    v = i + 1; F = np.array(l['freq']); A = np.array(l['amp']); D = np.maximum(np.array(l['decay']), .3)
    fm = F[np.argmax(np.where(F < 600, A ** 2 / D, 0))]; pair = [k for k in np.where((np.abs(np.log(F / fm)) < np.log(1.1)) & (A > 0))[0]]
    xl, _ = sf.read(f'{WAV}/wavL/{drum}_v{v}.wav'); xr, _ = sf.read(f'{WAV}/wavR/{drum}_v{v}.wav'); o = onset(xl + xr)
    tgt = rip((env(xl[o:], fm) + env(xr[o:], fm)) / 2)
    weak = min(pair, key=lambda k: A[k]) if len(pair) > 1 else None
    def mrip(f):
        l['amp'] = A.copy().tolist()
        if weak is not None: l['amp'][weak] = float(A[weak] * f)
        json.dump(mm, open(tmp, 'w')); e = N.ModalDrum(tmp, vel_range_db=0, variation=False); e.strike(1 - i / (nl - 1)); y = e.render(int(2.8 * SR)); y = y[onset(y):]
        return rip(env(y, fm))
    r1 = mrip(1.0); f = 1.0
    if weak is not None and r1 > tgt:
        lo, hi = 0.0, 1.0
        for _ in range(9):
            mid = (lo + hi) / 2
            if mrip(mid) > tgt: hi = mid
            else: lo = mid
        f = (lo + hi) / 2
    mrip(f); rep.append('v%d target %.1f was %.1f -> x%.2f' % (v, tgt, r1, f))
os.remove(tmp)
mm['fix'] = mm.get('fix', '') + ' + mono: the stereo model summed, main pair beating set to the stereo listen (finish_models.py)'
json.dump(mm, open(f'{out}/{drum}_monotuned.json', 'w')); print(drum, ' | '.join(rep), flush=True)
