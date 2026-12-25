"""New drums (2026-12-22, Kris: a high mode lingers in the snare's tail, worst at high velocity; shorten, don't remove):
per layer, every tone from FLO to FHI that decays slower than the recording at its own pitch gets the recording's decay
rate. The recording's rate: its narrowband level (5.4 Hz bins, +-1 bin, (L+R)/2) fitted over its first 30 dB of ring after 0.12 s
(8 dB above its floor at least). Start levels are kept. Usage: decay_match.py IN OUT DRUM [FLO] [FHI]"""
import sys, json, numpy as np, soundfile as sf
from scipy.signal import stft
src, dst, drum = sys.argv[1:4]; FLO = float(sys.argv[4]) if len(sys.argv) > 4 else 700; FHI = float(sys.argv[5]) if len(sys.argv) > 5 else 4000
NOISE30 = bool(__import__('os').environ.get('NOISE30')); NFLO = float(__import__('os').environ.get('NFLO', 400)); SR = 44100; W = '/home/claude/work/newdrums'; m = json.load(open(src)); nl = len(m['layers']); NP = 8192
rep = []
for i, l in enumerate(m['layers']):
    v = i + 1; t0 = json.load(open(f'{W}/ana/{drum}_v{v}.json'))['t0']
    xl, _ = sf.read(f'{W}/wavL/{drum}_v{v}.wav'); xr, _ = sf.read(f'{W}/wavR/{drum}_v{v}.wav'); x = (xl[t0:] + xr[t0:]) / 2
    f, t, Z = stft(x, SR, nperseg=NP, noverlap=NP - 512); X = 20 * np.log10(np.abs(Z) + 1e-12)
    F = np.array(l['freq']); A = np.array(l['amp']); D = np.array(l['decay']); n = 0
    for k in np.where((F >= FLO) & (F <= FHI) & (A > 0))[0]:
        b = int(round(F[k] / (SR / NP))); L = X[b - 1:b + 2].max(0); fl = np.median(L[(t > t[-1] - 1.0)])
        L0 = L[np.argmin(abs(t - 0.12))]; s = (t > 0.12) & (t < 1.5) & (L > fl + 8) & (L > L0 - 30)   # its first 30 dB of ring
        if s.sum() < 6: continue
        r = -np.polyfit(t[s], L[s], 1)[0] / 8.686            # nepers/s
        if r > D[k] * 1.2: D[k] = r; n += 1
    l['decay'] = D.tolist()
    # the noise bands too: none decays slower than the recording's noise in that band (same channel), measured as the
    # median over the band's 5.4 Hz bins in each frame, so the recording's own ringing tones don't count as noise
    nn = 0
    for key, xc in (('noise', xl[t0:]), ('noise_r', xr[t0:])):
        _, tq, Zc = stft(xc, SR, nperseg=NP, noverlap=NP - 512); Xc = 20 * np.log10(np.abs(Zc) + 1e-12)
        for b in l.get(key, []):
            if not (NFLO <= b['lo'] < 8000) or b['peak_rms'] <= 0: continue
            bb = (f >= b['lo']) & (f < b['hi'])
            e = np.median(Xc[bb], 0); fl = np.median(e[tq > tq[-1] - 1.0])
            ss = (tq > 0.05) & (tq < 1.5) & (e > fl + 8)      # the whole tail (wires on: the wires keep their sustain)
            if NOISE30: e0 = e[np.argmin(abs(tq - 0.05))]; ss &= (e > e0 - 30)   # wires off: its first 30 dB, as the tones
            if ss.sum() < 6: continue
            r = -np.polyfit(tq[ss], e[ss], 1)[0] / 8.686
            if r > b['decay'] * 1.2: b['decay'] = float(r); nn += 1
    rep.append(f'v{v} {n} tones, {nn} noise bands')
m['articulations']['head']['layers'] = json.loads(json.dumps(m['layers']))
m['fix'] = m.get('fix', '') + f' + tones {FLO:.0f}-{FHI:.0f} Hz decaying slower than the recording at their pitch given its rate (tools/decay_match.py)'
json.dump(m, open(dst, 'w')); print(drum, 'shortened per layer:', ' '.join(rep))
