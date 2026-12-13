"""Band matching through the engine (as the roto-toms' refine and the SP models' noise_match): for each
articulation layer, per 1/3-octave band, the layer's modes and noise bands there are set so the engine's hit
matches the recording over 0-600 ms: the error's level moves amplitudes, its slope over time moves decay
rates (a mode's ring at most twice the fit's, and no longer than 2.5 s unless the fit found it longer; its level at most +12 dB). Bands at the recording's floor (room, hum: its level over the last 0.25 s + 8 dB) are left out.
Writes the model in place; the transient (pulses, modes, burst) is not touched."""
import sys, os, json, copy, tempfile, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); sys.path.insert(0, '/home/claude/work')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import butter, sosfiltfilt
EDG = [100 * 2 ** (k / 3) for k in range(0, 23)]; BANDS = list(zip(EDG[:-1], EDG[1:]))
WIN = [(0, .005), (.005, .02), (.02, .08), (.08, .25), (.25, .6)]; TC = np.array([np.mean(w) for w in WIN]); WW = np.array([1, 1, 1, 1.5, 2.5])   # the ring weighs more: one exponential per mode can't hold both
SOS = [butter(3, [lo, min(hi, 20000)], 'band', fs=SR, output='sos') for lo, hi in BANDS]
def levels(y):
    out = np.zeros((len(BANDS), len(WIN)))
    for a, s in enumerate(SOS):
        z = sosfiltfilt(s, y)
        for b, (t0, t1) in enumerate(WIN): out[a, b] = 10 * np.log10(np.mean(z[int(t0 * SR):int(t1 * SR)] ** 2) + 1e-20)
    return out
def floor(x):
    tail = x[-int(0.25 * SR):] if len(x) > int(1.1 * SR) else x[-int(0.15 * SR):]
    return np.array([10 * np.log10(np.mean(sosfiltfilt(s, tail) ** 2) + 1e-20) for s in SOS])
def band_of(f):
    for i, (lo, hi) in enumerate(BANDS):
        if lo <= f < hi: return i
    return -1
def match(m, art, li, wav, iters=20):
    x, _ = sf.read(wav); x = x[onset(x):]; n = int(0.62 * SR)
    Lx = levels(x[:n]); ok = (Lx > Lx.max() - 55) & (Lx > floor(x)[:, None] + 8)
    L = m['articulations'][art]['layers'][li]; nl = len(m['articulations'][art]['layers'])
    vel = 1 - li / (nl - 1) if nl > 1 else 1.0
    A0 = np.array(L['amp']); D0 = np.array(L['decay']); F = np.array(L['freq']); mb = np.array([band_of(f) for f in F])
    nbb = np.array([band_of(np.sqrt(b['lo'] * b['hi'])) for b in L['noise']])
    tmp = tempfile.mktemp(suffix='.json'); best = None
    for it in range(iters):
        if art == 'head': m['layers'] = m['articulations']['head']['layers']
        json.dump(m, open(tmp, 'w'))
        e = ModalDrum(tmp, vel_range_db=0, variation=False); e.strike(vel, art=art); y = e.render(n + 3000); y = y[onset(y):][:n]
        err = levels(y) - Lx; score = np.sqrt(np.sum((err ** 2 * WW)[ok]) / np.sum((np.ones_like(err) * WW)[ok]))
        if best is None or score < best[0]: best = (score, copy.deepcopy(L), it)
        A = np.array(L['amp']); D = np.array(L['decay'])
        for b in range(len(BANDS)):
            w = ok[b] * WW
            if w.sum() < 2: continue
            X = np.stack([np.ones(len(WIN)), TC], 1) * w[:, None]
            c, s_ = np.linalg.lstsq(X, err[b] * w, rcond=None)[0]
            sel = (mb == b) & (A > 0)
            D[sel] = np.clip(D[sel] + 0.5 * s_ / 8.686, np.maximum(0.5 * D0[sel], np.minimum(D0[sel], 6.91 / 2.5)), 3000); A[sel] = np.minimum(A[sel] * 10 ** (-0.5 * c / 20), 4 * A0[sel])
            for j in np.where(nbb == b)[0]:
                bd = L['noise'][j]; bd['decay'] = float(np.clip(bd['decay'] + 0.5 * s_ / 8.686, 6.91, 3000)); bd['peak_rms'] *= 10 ** (-0.5 * c / 20)
        L['amp'] = A.tolist(); L['decay'] = D.tolist()
    os.remove(tmp)
    m['articulations'][art]['layers'][li] = best[1]
    return best[0], best[2]
if __name__ == '__main__':
    path, art, wavbase, nl = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
    m = json.load(open(path))
    for li in range(nl):
        s, it = match(m, art, li, f'wav/{wavbase}_v{li + 1}.wav'); print(f'{os.path.basename(path)} {art} v{li + 1}: weighted rms err {s:.2f} dB (iteration {it})', flush=True)
    m['layers'] = m['articulations']['head']['layers']
    m['fix'] = m.get('fix', '') + f' + {art} band-matched through the engine (tools/bandmatch.py)'
    json.dump(m, open(path, 'w'))
