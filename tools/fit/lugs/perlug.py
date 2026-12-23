"""Per-lug tension prototype (Kris, 2026-12-23): each batter-head lug turned on its own, the head's modes worked out
from the tension it gives (Rayleigh-Ritz on the ideal membrane's mode shapes), applied to a fitted model's tones.

0 everywhere = the model as recorded. A lug's turn changes the tension at its place on the rim; the tension around the
rim (smoothed between lugs) sets up a stress field inside the head (a disc's in-plane stress for each angular harmonic,
Membrane.field), and The
stiffness change couples the modes the recording has (each slot labelled with an ideal membrane mode by its ratio to
the fundamental; slots under 1.4x go with the fundamental), so modes shift (the mean tension: all of them), split
(m >= 1 pairs) and mix with their neighbours (the overtones pushed off their recorded ratios, levels moved between
them). Each slot becomes the new modes it projects onto, each at its share of the slot's level as the stick at its angle drives
it and hears it there (so at 0 a split pair's two halves add back to the slot exactly).

Usage (library): build(model_json, lugs_turns, strike_angle, ...) -> expanded model dict."""
import json, copy, numpy as np
from scipy.special import jv, jvp, jn_zeros

J01 = 2.404825557695773
QT = None   # tension change per quarter turn, calibrated below


def table(maxratio):
    t = []
    for m in range(0, 60):
        z = jn_zeros(m, 30)
        for n, j in enumerate(z, 1):
            if j / J01 <= maxratio: t.append((m, n, j))
    return sorted(t, key=lambda x: x[2])


def labels(F, E, fmain, maxratio=12.0, fund_upto=1.4):
    """each slot's (m, n) family, or None above maxratio"""
    tab = table(maxratio + 0.5); rat = np.array([j / J01 for _, _, j in tab])
    out = []
    for f in F:
        r = f / fmain
        if r < fund_upto: out.append((0, 1))
        elif r > maxratio: out.append(None)
        else:
            i = int(np.argmin(np.abs(np.log(rat / r)) + (rat < 1.01) * 9))   # never (0,1) above fund_upto
            out.append(tab[i][:2])
    return out


class Membrane:
    def __init__(self, fams, Nr=110, Nt=220):
        self.fams = fams
        r = (np.arange(Nr) + 0.5) / Nr; t = 2 * np.pi * np.arange(Nt) / Nt
        R, T = np.meshgrid(r, t, indexing='ij'); self.R, self.T = R.ravel(), T.ravel()
        self.w = (self.R * (1.0 / Nr) * (2 * np.pi / Nt))
        self.vec = []   # (family index, 'c'/'s')
        dr, dt = [], []
        for fi, (m, n) in enumerate(fams):
            j = jn_zeros(m, n)[-1]
            Jr = j * jvp(m, j * self.R); Jm = jv(m, j * self.R)
            for o in (('c',) if m == 0 else ('c', 's')):
                ang = np.cos(m * self.T) if o == 'c' else np.sin(m * self.T)
                dang = (-m * np.sin(m * self.T)) if o == 'c' else (m * np.cos(m * self.T))
                a = Jr * ang; b = Jm * dang / self.R
                nrm = np.sqrt(np.sum((a * a + b * b) * self.w))
                dr.append(a / nrm); dt.append(b / nrm); self.vec.append((fi, o))
        self.Dr = np.array(dr); self.Dt = np.array(dt)

    def field(self, eps, lug_angles, N, Q=48):
        """the head's prestress change (in units of its even tension) from per-lug tension changes eps (fractions): the
        rim's radial tension around the rim (smoothed between lugs) and the stress it sets up inside a disc (Airy, regular
        at the centre, no shear at the rim). Harmonic q (2 and up): s_rr = q/2 r^(q-2) - (q-2)/2 r^q,
        s_tt = -q/2 r^(q-2) + (q+2)/2 r^q, s_rt = -q/2 (r^(q-2) - r^q) (sine part). The mean: an even change of
        tension. q = 1 would be a net pull on the head: the hoop takes it, so none."""
        c0 = float(np.mean(eps))
        srr = np.full_like(self.R, c0); stt = np.full_like(self.R, c0); srt = np.zeros_like(self.R)
        R = self.R
        for q in range(2, Q + 1):
            c = (2.0 / N) * np.sum(eps * np.exp(-1j * q * lug_angles)) * np.exp(-(q / (1.5 * N)) ** 2)
            if abs(c) < 1e-9: continue
            cq = np.real(c * np.exp(1j * q * self.T)); sq = np.imag(c * np.exp(1j * q * self.T))
            srr += (q / 2 * R ** (q - 2) - (q - 2) / 2 * R ** q) * cq
            stt += (-q / 2 * R ** (q - 2) + (q + 2) / 2 * R ** q) * cq
            srt += (-q / 2 * (R ** (q - 2) - R ** q)) * sq
        return srr, stt, srt

    def solve(self, omega, delta):
        """omega per basis vector (rad/s); delta = (s_rr, s_tt, s_rt) -> new omegas, eigenvectors (columns)"""
        srr, stt, srt = delta
        G = (self.Dr * (self.w * srr)) @ self.Dr.T + (self.Dt * (self.w * stt)) @ self.Dt.T
        X = (self.Dr * (self.w * srt)) @ self.Dt.T; G = G + X + X.T
        K = np.diag(omega ** 2) + omega[:, None] * G * omega[None, :]
        w2, V = np.linalg.eigh(K)
        return np.sqrt(np.maximum(w2, 1e-9)), V


def calibrate():
    """quarter turn -> tension change: one lug on a 10-lug head opens the (1,1) pair by 2 % (the measurement Lug
    Detune's character was tuned from: a 14" snare's (1,1) split 2 % tuned, 4 % after a quarter turn on one lug)"""
    mem = Membrane([(1, 1)], Nr=160, Nt=320)
    N = 10; ang = 2 * np.pi * np.arange(N) / N
    om = np.array([1.0, 1.0])
    def split(e):
        eps = np.zeros(N); eps[0] = e
        w, _ = mem.solve(om, mem.field(eps, ang, N)); return w[1] / w[0] - 1
    lo, hi = 0.01, 2.0
    for _ in range(60):
        mid = 0.5 * (lo + hi); (lo, hi) = (mid, hi) if split(mid) < 0.02 else (lo, mid)
    return 0.5 * (lo + hi)


def build(m, turns, strike_angle, strike_r, lug_offset=0.0, keep=0.03, fund_upto=1.4, maxratio=12.0):
    """the model m (dict, a stereo or mono drum) with the head's lugs turned by `turns` (quarter turns per lug, + tighter,
    lug 1 at lug_offset rad, counted the way angles run), struck at (strike_r, strike_angle)"""
    global QT
    if QT is None: QT = calibrate()
    arts = m.get('articulations') or {'head': {'layers': m['layers']}}
    HL = arts['head']['layers']; mid = len(HL) // 2
    F = np.array(HL[mid]['freq']); A = np.array(HL[mid]['amp']); D = np.array(HL[mid]['decay'])
    E = A ** 2 / np.maximum(D, .5)
    low = F < 600; fmain = F[low][np.argmax(E[low])]
    lab = labels(F, E, fmain, maxratio, fund_upto)
    fams = sorted({l for l in lab if l is not None}, key=lambda x: jn_zeros(x[0], x[1])[-1])
    fi = {f: i for i, f in enumerate(fams)}
    # each family's frequency: its slots' energy-weighted (log) mean
    ff = np.array([np.exp(np.sum([E[k] * np.log(F[k]) for k, l in enumerate(lab) if l == f]) /
                          max(np.sum([E[k] for k, l in enumerate(lab) if l == f]), 1e-30)) for f in fams])
    mem = Membrane(fams)
    om = np.array([2 * np.pi * ff[f] for f, _ in mem.vec])
    N = len(turns); ang = lug_offset + 2 * np.pi * np.arange(N) / N
    eps = QT * np.asarray(turns, float)
    w, X = mem.solve(om, mem.field(eps, ang, N))
    # the stick's excitation of each family's vectors at (strike_r, strike_angle)
    tones = {}   # slot -> [(ratio, coef)]
    for k, l in enumerate(lab):
        if l is None: tones[k] = [(1.0, 1.0)]; continue
        mm, n = l; j = jn_zeros(mm, n)[-1]; f = fi[l]
        idx = [i for i, (g, o) in enumerate(mem.vec) if g == f]
        s = np.array([np.cos(mm * strike_angle) if mem.vec[i][1] == 'c' else np.sin(mm * strike_angle) for i in idx])
        s = s / (np.linalg.norm(s) + 1e-12)
        c2 = (X[idx, :].T @ s) ** 2     # each new mode as the stick drives it and hears it there (its share, sum 1)
        base = 2 * np.pi * ff[f]
        # modes at one frequency (a pair the lugs leave unsplit) are one tone
        grp = {}
        for e in range(len(w)):
            if c2[e] < 1e-12: continue
            key_ = next((g for g in grp if abs(w[g] / w[e] - 1) < 1e-7), e)
            grp[key_] = grp.get(key_, 0.0) + c2[e]
        sel = [g for g in sorted(grp, key=lambda g: -grp[g]) if grp[g] >= keep][:4]
        tot = np.sum([grp[g] for g in sel])
        tones[k] = [(w[g] / base, grp[g] / tot) for g in sel]
    out = copy.deepcopy(m); oarts = out.get('articulations') or {'head': {'layers': out['layers']}}
    order = [(k, r, c) for k in range(len(F)) for r, c in tones[k]]
    for a, v in oarts.items():
        for L in v['layers']:
            for key in ('freq', 'decay', 'amp', 'phase', 'glide_w'):
                if key not in L: continue
                src = L[key]; new = []
                for k, r, c in order:
                    x = src[k]
                    if key == 'freq': x = x * r
                    elif key == 'amp': x = x * abs(c)
                    new.append(float(x))
                L[key] = new
    if 'stereo' in out:
        out['stereo'] = {u: [out['stereo'][u][k] for k, _, _ in order] for u in ('uL', 'uR')}
    if out.get('edge'):
        out['edge']['amp'] = [[float(row[k] * abs(c)) for k, _, c in order] for row in out['edge']['amp']]
    if 'articulations' in out: out['layers'] = out['articulations']['head']['layers']
    out['K'] = len(order)
    kf = int(np.argmax(np.where(np.array([l == (0, 1) for l in lab]), E, 0)))
    info = dict(fmain=float(fmain), fams=len(fams), slots=len(F), tones=len(order), QT=QT,
                fund_cents=[round(float(1200 * np.log2(r)), 1) for r, _ in tones[kf]], fund_share=[round(float(c), 2) for _, c in tones[kf]])
    info['tones_by_slot'] = tones; info['labels'] = lab
    return out, info
