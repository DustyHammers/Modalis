"""Match a model's late ring (100-1500 Hz, 0.1-0.6 s) to its takes, mode by mode, per head layer.
 - each strong late peak of the take: the model's slots within +-1.5 % get the take's decay (slope ratio) and level at 0.2 s;
 - each strong late peak of the model with no take peak within 2 %: its slots decay faster until it is no louder than the
   take there (+3 dB) at 0.3 s.
Head layer i is take v{i+1} (v1 the hardest). Usage: late_refit.py MODEL.json TAKE_PREFIX OUT.json [iterations]"""
import sys, json, copy, tempfile, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import find_peaks
mpath, prefix, outp = sys.argv[1], sys.argv[2], sys.argv[3]; ITER = int(sys.argv[4]) if len(sys.argv) > 4 else 3
ART = sys.argv[5] if len(sys.argv) > 5 else 'head'
SR = E.SR; N, HOP = 4096, 441
M = json.load(open(mpath)); H = M['articulations']['head']['layers']; nl = len(M['articulations'][ART]['layers'])
def onset(x): return max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22)
def stft(x):
    w = np.hanning(N); fr = [x[a:a + N] * w for a in range(0, len(x) - N, HOP)]
    return 20 * np.log10(np.abs(np.fft.rfft(np.array(fr), axis=1)) + 1e-12)   # frame k centred at (k*HOP + N/2)/SR
F = np.fft.rfftfreq(N, 1 / SR); tc = lambda k: (k * HOP + N / 2) / SR
def render(model, vel):
    p = tempfile.mktemp(suffix='.json'); json.dump(model, open(p, 'w'))
    d = E.ModalDrum(p, variation=False); d.strike(vel, ART); y = d.render(int(1.0 * SR)); return y[onset(y):]
def track(S, f, rel=0.012):
    m = (F > f * (1 - rel)) & (F < f * (1 + rel)); return S[:, m].max(axis=1)
def peaks(S, k0, k1, n=12):
    s = S[k0:k1].mean(axis=0); m = (F > 100) & (F < 1500); p, _ = find_peaks(s[m], distance=6)
    o = p[np.argsort(-s[m][p])[:n]]; return F[m][o], s[m][o]
def line(t, y): a, b = np.polyfit(t, y, 1); return a, b
report = {}
L0 = H[0]; _f = np.array(L0['freq']); _a = np.array(L0['amp']); _m = (_f > 120) & (_f < 400); FM = float(_f[_m][np.argmax(_a[_m])])
print('f_main', round(FM, 1))
A0 = [np.array(L['amp']) for L in M['articulations'][ART]['layers']]; D0 = [np.array(L['decay']) for L in M['articulations'][ART]['layers']]
import os
N0 = [[b['decay'] for b in L['noise']] for L in M['articulations'][ART]['layers']]
for i in range(nl):
    if not os.path.exists(f'{prefix}_v{i + 1}.wav'): continue
    x, sr = sf.read(f'{prefix}_v{i + 1}.wav'); x = x if x.ndim == 1 else x[:, 0]; x = x[onset(x):]
    vel = 1 - i / max(1, nl - 1); ST = stft(x)
    k0, k1 = int((0.1 * SR - N / 2) / HOP), int((0.6 * SR - N / 2) / HOP); k1 = min(k1, len(ST))
    t = np.array([tc(k) for k in range(k0, k1)])
    floor = np.median(ST[-5:], axis=0) if len(ST) > 10 else None
    log = []
    L = M['articulations'][ART]['layers'][i]; fr = np.array(L['freq']); dc = np.array(L['decay']); am = np.array(L['amp'])
    cl = (fr > 0.75 * FM) & (fr < 1.25 * FM) & (am > 0)
    if cl.any() and ART == 'head':
        ds = dc[cl][np.argmax(am[cl])]; n_ = int(np.sum(dc[cl] < ds)); dc[cl] = np.maximum(dc[cl], ds); L['decay'] = dc.tolist()
        for nb in L['noise']:
            if nb['hi'] <= 2000 and nb['decay'] < ds: nb['decay'] = float(ds)
        # no slot rings much longer than the take does in its third-octave band (late slope, 0.08 s on, to 45 dB down)
        from scipy.signal import butter, sosfiltfilt
        nc = 0
        for k3 in range(int(np.floor(np.log2(100 / 1000) * 3)), int(np.ceil(np.log2(1500 / 1000) * 3)) + 1):
            lo, hi = 1000 * 2 ** ((k3 - 0.5) / 3), 1000 * 2 ** ((k3 + 0.5) / 3)
            yb = sosfiltfilt(butter(4, [lo, hi], 'bandpass', fs=SR, output='sos'), x); w = int(0.01 * SR); kk = len(yb) // w
            eb = 10 * np.log10(np.mean(yb[:kk * w].reshape(kk, w) ** 2, axis=1) + 1e-20)
            a_ = 8; b_ = a_ + int(np.argmax(eb[a_:] < eb.max() - 45)) if np.any(eb[a_:] < eb.max() - 45) else min(60, kk)
            if b_ - a_ < 5: continue
            sl = np.polyfit(np.arange(a_, b_) * 0.01, eb[a_:b_], 1)[0]
            if sl >= 0: continue
            db_ = -sl / 8.686; sel = (fr >= lo) & (fr < hi) & (am > 0) & (dc < 0.8 * db_); nc += int(sel.sum()); dc[sel] = 0.8 * db_
        L['decay'] = dc.tolist(); log.append(('band_cap', nc))
        log.append(('cluster', round(float(fr[cl][np.argmax(am[cl])])), round(6.91 / ds, 2), n_))
    for it in range(ITER):
        y = render(M, vel); SM = stft(y)[:len(ST)]
        # level match: the 150-300 Hz peak over the first 30 ms
        m = (F > 150) & (F < 300); g = ST[:3, m].max() - SM[:3, m].max(); SM = SM + g
        L = M['articulations'][ART]['layers'][i]; fr = np.array(L['freq']); dc = np.array(L['decay']); am = np.array(L['amp'])
        tf, tl = peaks(ST, k0, k1)
        for f in tf:
            T, Mo = track(ST, f)[k0:k1], track(SM, f)[k0:k1]
            ok = T > T.max() - 40
            if ok.sum() < 6: continue
            sT, bT = line(t[ok], T[ok]); sM, bM = line(t[ok], Mo[ok])
            sel = (np.abs(fr / f - 1) < 0.015) & (am > 0)
            if not sel.any() or sM >= -1: continue
            r = float(np.clip(sT / sM, 0.3, 2.5)) if sT < -1 else 0.4
            r = max(r, 1.0)   # no boosts: only ever shorter
            dnew = dc[sel] * r
            G = (sT * 0.2 + bT) - (sM * 0.2 + bM) + 8.686 * float(np.mean(dnew - dc[sel])) * 0.2
            G = float(np.clip(G, -15, 20)) * (0.7 if it < ITER - 1 else 1.0)
            if 0.85 * FM < f < 1.15 * FM: G = 0.0
            G = min(G, 0.0)   # no boosts: only ever quieter
            dc[sel] = dnew; am[sel] *= 10 ** (G / 20)
            if it == ITER - 1: log.append(('fit', round(f), round(r, 2), round(G, 1)))
        # every late excess, not only the peaks: model above take by more than 3 dB (0.25-0.45 s, +-1.5 % max) -> faster decay
        ka, kb = int((0.25 * SR - N / 2) / HOP), min(int((0.45 * SR - N / 2) / HOP), len(ST))
        from scipy.ndimage import maximum_filter1d
        Dd = (maximum_filter1d(SM[ka:kb], 7, axis=1) - maximum_filter1d(ST[ka:kb], 7, axis=1)).mean(axis=0)
        for s_ in np.where((fr > 100) & (fr < 1500) & (am > 0) & ~((fr > 0.75 * FM) & (fr < 1.25 * FM)))[0]:
            ex = float(np.interp(fr[s_], F, Dd)) - 3
            if ex > 0:
                dc[s_] += (ex if it == ITER - 1 else 0.7 * ex) / (8.686 * 0.35)
                if it == ITER - 1 and am[s_] > 0.05 * am.max(): log.append(('cap', round(fr[s_]), round(ex, 1)))
        # the noise bands under 2 kHz: no late excess either (they rang up to 1 s: the residual's tail, heard as a room)
        for nb in L['noise']:
            if nb['hi'] > 2000: continue
            mb = (F >= nb['lo']) & (F < nb['hi'])
            e_m = 10 * np.log10(np.mean(10 ** (SM[ka:kb][:, mb] / 10))); e_t = 10 * np.log10(np.mean(10 ** (ST[ka:kb][:, mb] / 10)))
            ex = e_m - e_t - 3
            if ex > 0:
                nb['decay'] += (ex if it == ITER - 1 else 0.7 * ex) / (8.686 * 0.35)
                if it == ITER - 1: log.append(('noise', round(nb['lo']), round(ex, 1)))
        # the total change per slot is limited: level -15 .. +12 dB, decay x 0.5 .. 2.5 of the original
        am = np.clip(am, A0[i] * 10 ** (-15 / 20), A0[i] * 10 ** (12 / 20)); dc = np.clip(dc, D0[i] * 0.3, D0[i] * 2.5)
        L['decay'] = dc.tolist(); L['amp'] = am.tolist()
    report[f'layer{i + 1}'] = log
# layers without a take (the rim's, derived from its one take): layer 1's changes, slot by slot
LL = M['articulations'][ART]['layers']
for i in range(nl):
    if os.path.exists(f'{prefix}_v{i + 1}.wav'): continue
    rd = np.array(LL[0]['decay']) / D0[0]; ra = np.divide(np.array(LL[0]['amp']), A0[0], out=np.ones_like(A0[0]), where=A0[0] > 0)
    LL[i]['decay'] = (D0[i] * rd).tolist(); LL[i]['amp'] = (A0[i] * ra).tolist()
    for k, b in enumerate(LL[i]['noise']): b['decay'] = N0[i][k] * LL[0]['noise'][k]['decay'] / N0[0][k]
    report[f'layer{i + 1}'] = 'from layer 1'
M['fix'] = (M.get('fix', '') + '; late ring matched to the takes mode by mode (late_refit.py)').lstrip('; ')
json.dump(M, open(outp, 'w')); print(json.dumps(report))
