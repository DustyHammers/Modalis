"""Per-lug tension prototype (Kris, 2026-12-23): each batter-head lug turned on its own, the head's modes worked out
from the tension it gives (Rayleigh-Ritz on the ideal membrane's mode shapes), applied to a fitted model's tones.

0 everywhere = the model as recorded. A lug's turn changes the tension at its place on the rim; the tension around the
rim (smoothed between lugs) sets up a stress field inside the head (a disc's in-plane stress for each angular harmonic,
Membrane.field), and The
stiffness change couples the modes the recording has (each slot labelled with an ideal membrane mode by its ratio to
the fundamental; slots under 1.4x go with the fundamental), so modes shift (the mean tension: all of them), split
(m >= 1 pairs) and mix with their neighbours (the overtones pushed off their recorded ratios, levels moved between
them). Each slot becomes the new modes it projects onto, in proportion to its share as the stick at its angle drives each and
hears it there, with the slot's energy kept (modes at one frequency are one tone, so at 0 the slot is exactly itself).

Usage (library): build(model_json, lugs_turns, strike_angle, ...) -> expanded model dict."""
import json, copy, zlib, numpy as np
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


LOOSE_FLOOR, TIGHT_TOP = 0.7, 1.0
# Kris, 2026-12-23: "use 1 full turn as the unit ... the strength would stay the same, for instance 1/8 equals 1 full
# turn. No drummer is turning a lug 1/8 of a turn." build() takes turns in that unit: one turn = what was an eighth
# (half of the calibrated quarter turn, about 10 % of that lug's tension)
TURN_Q = 0.5


def lug_tension(turns):
    """quarter turns -> the lug's tension change (fraction): QT per quarter turn near even, easing off so a lug never
    goes below 30 % of its tension (a full turn down: -58 %, not -82 %) and tightening flattening likewise"""
    global QT
    if QT is None: QT = calibrate()
    t = QT * np.asarray(turns, float)       # quarter-turn units (the calibration's)
    return np.where(t < 0, LOOSE_FLOOR * np.tanh(t / LOOSE_FLOOR), TIGHT_TOP * np.tanh(t / TIGHT_TOP))


def unevenness(mem, eps, ang, N):
    """the head's local unevenness: the stress change less its mean, squared (radial, hoop, shear), as a field"""
    srr, stt, srt = mem.field(eps, ang, N); c0 = float(np.mean(eps))
    return (srr - c0) ** 2 + (stt - c0) ** 2 + 2 * srt ** 2


def build(m, turns, strike_angle, strike_r, lug_offset=0.0, keep=0.03, fund_upto=1.4, maxratio=12.0, cap=64,
          bottom=True, slack_quarter=0.0, slack_max=1.0, bottom_turns=None):
    """the model m (dict, a stereo or mono drum) with the batter's lugs turned by `turns` (quarter turns per lug,
    + tighter, lug 1 at lug_offset rad, counted the way angles run), struck at (strike_r, strike_angle).
    - each new tone rings with the decay of what it is made of (its share of each mode family's ring);
    - bottom: the fundamental's two groups (at 1x and about 1.05x, in every redone tom) taken as the batter and bottom
      heads' coupled pair, the bottom head left as it is: the batter's even tension change moves the pair, how far
      apart they sit, how the hit shares between them and how long each rings (two coupled modes);
    - slack: every new mode's decay rate x (1 + g(x)), x its exposure to the head's unevenness (the unevenness field
      weighted by where the mode moves), g = slack_max (1 - exp(-x / x0)) rising gently and levelling off at slack_max,
      x0 set so the fundamental's rate goes up slack_quarter with one lug a quarter turn off: set by ear (none at 0);
    - cap: at most this many tones more than the model has, the weakest folded back into their slot's main tone;
    - bottom_turns: the bottom head's own lugs (whole turns per lug, at the batter's lugs' places; Kris, 2026-12-25).
      The bottom head is in the model only as the fundamental's coupled partner, so its lugs act there: their mean
      tension (its (0,1) mode in the stress they set up, as the batter's) moves the bottom head's own pitch, which
      moves the pair, and their unevenness damps the pair's modes by their bottom head share (the slack term, as the
      batter's). None or all 0: exactly what the batter alone gives (the top head is unchanged)."""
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
    members = {f: [k for k, l in enumerate(lab) if l == f] for f in fams}
    ff = np.array([np.exp(np.sum(E[members[f]] * np.log(F[members[f]])) / max(np.sum(E[members[f]]), 1e-30)) for f in fams])
    mem = Membrane(fams)
    om = np.array([2 * np.pi * ff[f] for f, _ in mem.vec])
    vfam = np.array([f for f, _ in mem.vec])
    N = len(turns); ang = lug_offset + 2 * np.pi * np.arange(N) / N
    turns = list(np.asarray(turns, float) * TURN_Q)   # Kris's turns -> the calibration's quarter turns
    eps = lug_tension(turns)
    w, X = mem.solve(om, mem.field(eps, ang, N))
    comp = np.zeros((len(fams), len(w)))            # each new mode's make-up: its share of each family
    for i, f in enumerate(vfam): comp[f] += X[i] ** 2
    # each slot -> its new modes: (mode, share)
    raw = {}
    for k, l in enumerate(lab):
        if l is None: raw[k] = [(None, 1.0)]; continue
        mm, n = l; f = fi[l]
        idx = [i for i in range(len(vfam)) if vfam[i] == f]
        sv = np.array([np.cos(mm * strike_angle) if mem.vec[i][1] == 'c' else np.sin(mm * strike_angle) for i in idx])
        sv = sv / (np.linalg.norm(sv) + 1e-12)
        c2 = (X[idx, :].T @ sv) ** 2     # each new mode as the stick drives it and hears it there (its share, sum 1)
        grp = {}
        for e in range(len(w)):
            if c2[e] < 1e-12: continue
            key_ = next((g for g in grp if abs(w[g] / w[e] - 1) < 1e-7), e)   # modes at one frequency: one tone
            grp[key_] = grp.get(key_, 0.0) + c2[e]
        sel = [g for g in sorted(grp, key=lambda g: -grp[g]) if grp[g] >= keep][:4]
        tot = np.sum([grp[g] for g in sel]); raw[k] = [(g, grp[g] / tot) for g in sel]
    # the cap: the extra tones ranked by their energy; the rest folded into their slot's main tone
    extra = sorted([(E[k] * c, k, j) for k, t in raw.items() for j, (g, c) in enumerate(t) if j > 0], reverse=True)
    kept = {(k, j) for _, k, j in extra[:cap]}
    for k, t in raw.items():
        if len(t) > 1:
            keep_t = [t[0]] + [x for j, x in enumerate(t) if j > 0 and (k, j) in kept]
            tot = sum(c for _, c in keep_t); raw[k] = [(g, c / tot) for g, c in keep_t]
    # the fundamental's coupled pair (batter and bottom head)
    pair = None
    if bottom:
        r = F / fmain; f01 = [k for k, l in enumerate(lab) if l == (0, 1)]
        g1 = [k for k in f01 if abs(r[k] - 1) < 0.025]; g2 = [k for k in f01 if 1.025 <= r[k] < 1.075]
        if g1 and g2 and E[g2].sum() > 0:
            E1, E2 = E[g1].sum(), E[g2].sum()
            f1 = np.exp(np.sum(E[g1] * np.log(F[g1])) / E1); f2 = np.exp(np.sum(E[g2] * np.log(F[g2])) / E2)
            A1, A2 = np.sqrt(np.sum(A[g1] ** 2)), np.sqrt(np.sum(A[g2] ** 2))
            th = np.arctan(np.sqrt(A2 / A1))      # the struck batter's share in each (cos^2, sin^2), as each tone's level
            mc, half = (f1 + f2) / 2, (f2 - f1) / 2
            fb, fr, kap = mc - half * np.cos(2 * th), mc + half * np.cos(2 * th), half * np.sin(2 * th)
            # the batter's own (0,1) move: the (0,1) family's new mode it projects onto most
            e01 = raw[g1[int(np.argmax(E[g1]))]][0][0]
            sb = w[e01] / (2 * np.pi * ff[fi[(0, 1)]])
            fb2 = fb * sb
            sr, eps_b = 1.0, None
            if bottom_turns is not None and np.any(np.asarray(bottom_turns, float) != 0):
                # the bottom head's lugs: its (0,1) mode in the stress they set up (its lugs where the batter's are)
                eps_b = lug_tension(list(np.asarray(bottom_turns, float) * TURN_Q))
                m01 = Membrane([(0, 1)])
                sr = float(m01.solve(np.array([1.0]), m01.field(eps_b, ang, N))[0][0])
            fr = fr * sr
            mc2 = (fb2 + fr) / 2; half2 = np.sqrt(((fr - fb2) / 2) ** 2 + kap ** 2)
            th2 = 0.5 * np.arctan2(2 * kap, fr - fb2)
            a1, a2 = np.cos(th2) ** 2 / np.cos(th) ** 2, np.sin(th2) ** 2 / np.sin(th) ** 2
            nrm = np.sqrt((A1 ** 2 + A2 ** 2) / (a1 ** 2 * A1 ** 2 + a2 ** 2 * A2 ** 2))   # the pair's energy kept
            pair = dict(g1=g1, g2=g2, r1=(mc2 - half2) / f1, r2=(mc2 + half2) / f2, th=th, th2=th2, a1=a1 * nrm, a2=a2 * nrm,
                        sr=sr, eps_b=eps_b)
    # each new mode's exposure to the unevenness (the basis is orthonormal in gradient energy)
    expo = np.zeros(len(w)); gsat = lambda x: 0.0
    if slack_quarter:
        Uf = unevenness(mem, eps, ang, N); wu = mem.w * Uf
        Gu = (mem.Dr * wu) @ mem.Dr.T + (mem.Dt * wu) @ mem.Dt.T
        expo = np.einsum('ie,ij,je->e', X, Gu, X)
        # x0 from one lug a quarter turn off: the fundamental's (an axisymmetric mode: any lug the same)
        i01 = [i for i in range(len(vfam)) if vfam[i] == fi[(0, 1)]][0]
        U1 = unevenness(mem, lug_tension([-1.0] + [0.0] * (N - 1)), ang, N); w1 = mem.w * U1
        xq = float(np.sum(w1 * (mem.Dr[i01] ** 2 + mem.Dt[i01] ** 2)))
        x0 = -xq / np.log(1 - slack_quarter / slack_max)
        gsat = lambda x: slack_max * (1 - np.exp(-x / x0))
    xb = 0.0
    if slack_quarter and pair and pair['eps_b'] is not None:
        # the bottom head's (0,1) exposure to its own lugs' unevenness, as the batter's fundamental's
        Ub = unevenness(mem, pair['eps_b'], ang, N); wb = mem.w * Ub
        i01b = [i for i in range(len(vfam)) if vfam[i] == fi[(0, 1)]][0]
        xb = float(np.sum(wb * (mem.Dr[i01b] ** 2 + mem.Dt[i01b] ** 2)))
    hi_fams = [fi[f] for f in fams[-10:]]
    e_hi = [e for e in range(len(w)) if np.argmax(comp[:, e]) in hi_fams]
    expo_hi = float(np.mean(expo[e_hi])) if e_hi else 0.0
    e01 = None
    if (0, 1) in fi:
        k01 = [k for k, l in enumerate(lab) if l == (0, 1)]
        e01 = raw[k01[int(np.argmax(E[k01]))]][0][0]
    out = copy.deepcopy(m); oarts = out.get('articulations') or {'head': {'layers': out['layers']}}
    order = [(k, j) for k in range(len(F)) for j in range(len(raw[k]))]
    def tone(k, j):
        g, c = raw[k][j]
        c = c / np.sqrt(sum(x * x for _, x in raw[k]))     # a slot's energy kept however it splits
        if pair and k in pair['g1']: return pair['r1'], c * pair['a1'], 'g1'
        if pair and k in pair['g2']: return pair['r2'], c * pair['a2'], 'g2'
        if g is None: return 1.0, c, None
        return w[g] / (2 * np.pi * ff[fi[lab[k]]]), c, g
    T = {kj: tone(*kj) for kj in order}
    for a, v in oarts.items():
        for L in v['layers']:
            Ls = {key: list(L[key]) for key in ('freq', 'decay', 'amp', 'phase', 'glide_w') if key in L}
            Ea = np.array(Ls['amp']) ** 2 / np.maximum(np.array(Ls['decay']), .5)
            Dfam = np.array([np.sum(Ea[members[f]] * np.array(Ls['decay'])[members[f]]) / max(np.sum(Ea[members[f]]), 1e-30)
                             if np.sum(Ea[members[f]]) > 0 else np.mean(np.array(Ls['decay'])[members[f]]) for f in fams])
            if pair:   # the two heads' own ring, from the pair's two decays and the batter's share in each
                d1 = np.sum(Ea[pair['g1']] * np.array(Ls['decay'])[pair['g1']]) / max(np.sum(Ea[pair['g1']]), 1e-30)
                d2 = np.sum(Ea[pair['g2']] * np.array(Ls['decay'])[pair['g2']]) / max(np.sum(Ea[pair['g2']]), 1e-30)
                c1, s1 = np.cos(pair['th']) ** 2, np.sin(pair['th']) ** 2
                # (only where the batter's shares tell the two heads apart: near an even split the pair's decays say
                # nothing about each head's own, and they stay as recorded)
                q1 = q2 = 1.0
                if abs(c1 - s1) > 0.3:
                    db, dr = np.linalg.solve([[c1, s1], [s1, c1]], [d1, d2])
                    if db > 0 and dr > 0:
                        c2_, s2_ = np.cos(pair['th2']) ** 2, np.sin(pair['th2']) ** 2
                        q1 = float(np.clip((c2_ * db + s2_ * dr) / d1, 0.5, 2.0)); q2 = float(np.clip((s2_ * db + c2_ * dr) / d2, 0.5, 2.0))
            for key in Ls: L[key] = []
            for k, j in order:
                r_, c_, g = T[(k, j)]
                L['freq'].append(float(Ls['freq'][k] * r_))
                L['amp'].append(float(Ls['amp'][k] * c_))
                L['phase'].append(float(Ls['phase'][k]))
                if 'glide_w' in Ls: L['glide_w'].append(float(Ls['glide_w'][k]))
                d = Ls['decay'][k]
                if g == 'g1': d = d * q1
                elif g == 'g2': d = d * q2
                elif g is not None:     # what the new mode is made of: its own family as the slot rings, the rest as theirs
                    fo = fi[lab[k]]; cm = comp[:, g]
                    d = cm[fo] * d + float(np.sum(np.delete(cm * Dfam, fo)))
                if slack_quarter:
                    ex = expo[e01] if g in ('g1', 'g2') else (expo_hi if g is None else expo[g])
                    d = d * (1 + gsat(ex))
                    if xb > 0 and g in ('g1', 'g2'):   # the pair's mode by its share of the bottom head
                        share_b = np.sin(pair['th2']) ** 2 if g == 'g1' else np.cos(pair['th2']) ** 2
                        d = d * (1 + share_b * gsat(xb))
                L['decay'].append(float(d))
    if 'stereo' in out:
        out['stereo'] = {u: [out['stereo'][u][k] for k, _ in order] for u in ('uL', 'uR')}
    if out.get('edge'):
        out['edge']['amp'] = [[float(row[k] * T[(k, j)][1]) for k, j in order] for row in out['edge']['amp']]
    if 'articulations' in out: out['layers'] = out['articulations']['head']['layers']
    out['K'] = len(order)
    kf = int(np.argmax(np.where(np.array([l == (0, 1) for l in lab]), E, 0)))
    info = dict(fmain=float(fmain), slots=len(F), tones=len(order), QT=QT, fund_damp=round(float(gsat(expo[e01])) if e01 is not None else 0.0, 3),
                fund_cents=round(float(1200 * np.log2(T[(kf, 0)][0])), 1))
    if pair:
        info['pair'] = dict(cents1=round(float(1200 * np.log2(pair['r1'])), 1), cents2=round(float(1200 * np.log2(pair['r2'])), 1),
                            share2_db=round(float(10 * np.log10(np.tan(pair['th2']) ** 2 / np.tan(pair['th']) ** 2)), 1),
                            bottom_cents=round(float(1200 * np.log2(pair['sr'])), 1), bottom_damp=round(float(gsat(xb)) if xb > 0 else 0.0, 3))
    return out, info


def random_turns(key, N, amount, max_turns=4.0, head='top'):
    """LUG DETUNE as random lug turns (Kris, 2026-12-25): every lug of a head turned by a fixed random pattern, its own
    per drum and head (seeded from the drum's key and the head), zero mean in turns (the head's even tension, so its
    pitch, stays near where Tune puts it), its largest lug at max_turns; the slider (amount, 0..1) scales it. Turns
    may be fractions here: the slider is continuous (the LUGS page's own turns are whole)."""
    r = np.random.default_rng(zlib.crc32((key + ':' + head).encode())).uniform(-1.0, 1.0, N)
    r = r - r.mean(); r = r / np.max(np.abs(r))
    return list(amount * max_turns * r)
