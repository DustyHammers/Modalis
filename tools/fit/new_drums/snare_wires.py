"""The Snare's Wire Tension (Kris, 2026-12-22, sweep S32; loose side reworked 2026-12-23, variant K, then V3 the same day):
the Python reference for the plugin (Drum::setWireContact).

V3 (Kris, 2026-12-23: loosening, the head never sounded like the wires-off head, "snares-on head with loose floppy wires",
and the loose end got louder and clipped; class Snare3, the Snare's reference now; K stays below for the copper, the
piccolo and the Popcorn Snare, copper_wires.py and sp_wires.py):
 - the head goes all the way to the target (HU3 1), the target's long rings capped at the wires-off drum's (target_cap.py:
   its 1069 Hz rang 1.9 s, a bell as the wires loosened);
 - the wires' noise split at the head's range (each band's weight w 1 below SPLIT[0], 0 above SPLIT[1], log between): the
   low part does not come up, it fades as the wires loosen (x (1 - L)) and the wires-off drum's own noise comes in there
   (x L); the high part, the rattle, as K with XDB3 0 dB (it does not rise against the head; k from its own energy);
 - the level (LVL): each hit x a gain from a table over articulation, velocity and knob that keeps its loudness (K-weighted
   energy over 0.4 s, both channels) at the default's, tight to loose; the gain is on everything but the stick's transient
   (its click, pulses and burst: the rim shot's crack stays as it is, level_gain).

The knob: 0 (tight) .. V0 (0.15, the default) .. 1 (loose). At V0 the Snare plays its wires-on model as fitted
(SNRE_990_Main_on: no wire sustain stretch), with its R channel's noise partly L's (the recording's L/R likeness).
 - Tight side (0 .. V0): the copper's range (snare_tension.py's at_s, s 0 .. 0.5 through its t -> s table, t = 0.348 x
   knob / V0), toward the wires-on model a little tighter: the wires shorter, the body's low tones a little damped.
 - Loose side (V0 .. 1, L = (knob - V0) / (1 - V0)): the wires as things that hit the head.
   * The head's motion h: the bank's tones below 3.6 x the main note, (L + R) / 2, over its peak at full velocity
     (the head hit at the default strike: HNORM).
   * NW wire groups, each a mass on a spring (rates FW x 0.85 .. 1.15 Hz, damping 0.02) pulled up to -pre, pressed
     on the head; where a wire is above the head surface a linear contact (FC Hz, damping 0.3) pushes it down: tight,
     they follow the head and leave it on the biggest cycles; loosened, the preload drops (pre x (1 - L / GAP), a gap
     past GAP) and the springs slacken (FW x (1 - SLACK L)): they leave it on ever smaller cycles and slap back.
   * The buzz b: the contact force (mean over the groups) above 1 kHz (2nd-order Butterworth); its level E the rms
     over 3 ms (one pole), the grain the rms over 0.3 ms. The same wires at the default's preload give E_fit.
   * The wires' level follows the contact smoothly (K, 2026-12-23; S32 gated the noise by the buzz's 0.3 ms grain, which
     sounded bit-crushed): E the buzz's rms over ENV_MS, E_fit the same wires' at the default's preload, x = clip(E / E_fit,
     0, 30)^w, w a smoothstep of L / RAMP (no step from the default), g = x smoothed over GS_MS (starting at 1 at each hit).
   * The wires' noise (the model's noise bands, their tone as fitted) x k g; looser, the bands' decay rates move to their
     median (one tail: no band outlasting the rest, the "swoosh") and slow by (1 - DL L): rate^(1 - L) median^L (1 - DL L).
     k per hit, from a table over articulation, velocity and L, sets the wires against the head: their energy over the
     tones' (200 Hz-12 kHz, 30-300 ms) the default's x XDB dB x L.
   * The wires-off noise fills in where the wires stop touching: the target's noise bands x w (1 - clip(E_s, 0, 1)),
     E_s the one-pole 3 ms smoothing of x k 10^(-XDB L / 20).
   * The head comes forward: each slot's amplitude and decay rate move to the target's (u = HU L), the target being the
     wires-off recordings fitted onto the wires-on model's slots (onto_on.py: SNRE_992_Main_wire_target).
 - R channel noise: R's white noise per band = sqrt(rho) L's + sqrt(1 - rho) its own, rho = RHO + (RHO0 - RHO)
   exp(-t / TAU) from each hit; the burst noise L's (RHOB 1).
Usage (V3):
  snare_wires.py table ON TARGET OFF OUT.json                    the k and level tables
  snare_wires.py sweep ON TARGET OFF ART LAYER OUT_BASE [TABLE]  a knob sweep, one hit every 2 s (0, 0.06, 0.15, ... 1, wires off)"""
import sys, os, json, copy, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'prototype')); import engine as E
from scipy.signal import butter, sosfilt
from scipy.interpolate import PchipInterpolator
SR = E.SR
V0 = 0.15; FIT_T = 0.348
NW, FW, GAP, SLACK, FC, RAMP, PRE_FIT = 8, 120.0, 0.85, 0.5, 3000.0, 0.35, 0.0372
HU, XDB, DL, ENV_MS, GS_MS = 0.5, 6.0, 0.25, 10.0, 8.0
RHO, RHO0, TAU, RHOB = 0.03, 0.9, 0.01, 1.0
LOOSE_DB, KEPT1, TIGHT_DB, TIGHT_K, BODY_TIGHT = 7.0, 0.3, 2.0, (0.8, 0.5, 0.35), 1.12
TAB = [0.000, 0.057, 0.108, 0.153, 0.193, 0.229, 0.259, 0.284, 0.305, 0.322, 0.335, 0.343, 0.348]   # t -> s 0 .. 0.5 (24ths)
VELS = [1 - i / 6 for i in range(7)]; LS = [i / 10 for i in range(11)]; ARTS = ('head', 'rim', 'side')

def pchip3(v, s): return float(PchipInterpolator([0, 0.5, 1], v)(s))
def kband(fc): return TIGHT_K[0] if fc < 1000 else TIGHT_K[1] if fc < 4000 else TIGHT_K[2]
def tight_model(on, off, s):
    """snare_tension.py's at_s (the copper's range) with no wire sustain stretch, s 0 .. 0.5."""
    M = copy.deepcopy(on); w = 10 ** (-LOOSE_DB / 10)
    for art, A in M['articulations'].items():
        for i, L in enumerate(A['layers']):
            Lf = off['articulations'][art]['layers'][i]
            f = np.array(L['freq']); d = np.array(L['decay']); df = np.array(Lf['decay'])
            la = np.where(f < 600, np.log(BODY_TIGHT), 0.0); lc = np.where(f < 1500, (1 - KEPT1) * np.log(df / d), 0.0)
            L['decay'] = (d * np.exp(PchipInterpolator([0, 0.5, 1], np.vstack([la, np.zeros_like(la), lc]), axis=0)(s))).tolist()
            for b, bf in list(zip(L['noise'], Lf['noise'])) + list(zip(L.get('noise_r', []), Lf.get('noise_r', []))):
                fc = np.sqrt(b['lo'] * b['hi']); pk, nd, pf, ndf = b['peak_rms'], b['decay'], bf['peak_rms'], bf['decay']
                lpA = np.log(pk + 1e-12) - (TIGHT_DB / 20 * np.log(10) if fc < 1000 else 0); ldA = np.log(nd * (1 + kband(fc)))
                if pk > pf: lpC = 0.5 * np.log(pf ** 2 + w * (pk ** 2 - pf ** 2)); ldC = w * np.log(nd) + (1 - w) * np.log(ndf)
                else: lpC, ldC = np.log(pk + 1e-12), np.log(nd)
                b['peak_rms'] = float(np.exp(pchip3([lpA, np.log(pk + 1e-12), lpC], s))); b['decay'] = float(np.exp(pchip3([ldA, np.log(nd), ldC], s)))
    return M
def head_model(on, tg, u, L=0.0):
    """the head toward the target: each slot's amplitude and decay rate (u); the wires' noise bands' decay rates toward
    their median and slower (L)."""
    m = copy.deepcopy(on)
    if u <= 0 and L <= 0: return m
    for a, A in m['articulations'].items():
        for i, l in enumerate(A['layers']):
            lt = tg['articulations'][a]['layers'][i]
            D = np.array(l['decay']); Dt = np.array(lt['decay']); Ao = np.array(l['amp']); At = np.array(lt['amp'])
            l['amp'] = (Ao * (1 - u) + At * u).tolist(); l['decay'] = (D * (Dt / D) ** u).tolist()
            dc = float(np.median([b['decay'] for b in l['noise']]))
            for b in l['noise'] + l.get('noise_r', []): b['decay'] = b['decay'] ** (1 - L) * dc ** L * (1 - DL * L)
    return m

class Src:
    def __init__(s, base, q): s.base, s.q = base, q
    def standard_normal(s, n): x = s.base.standard_normal(n); s.q.append(x); return x
class Mix:
    def __init__(s, own, q, rho, rho0): s.own, s.q, s.rho, s.rho0, s.t = own, q, rho, rho0, 0
    def standard_normal(s, n):
        b = s.own.standard_normal(n); r = s.rho + (s.rho0 - s.rho) * np.exp(-(s.t + np.arange(n)) / (TAU * SR))
        if s.q and len(s.q[0]) == n: return np.sqrt(r) * s.q.pop(0) + np.sqrt(1 - r) * b
        return b
_tmp = '/tmp/_snw_%d.json' % os.getpid()
def render(m, vel, art, click=True, noise=True, amps=True, low_only=False, n=2.0):
    t = copy.deepcopy(m); f0 = m['f0']
    for a in t['articulations'].values():
        for l in a['layers']:
            if not amps: l['amp'] = [0.0] * len(l['amp'])
            elif low_only: l['amp'] = [x if f < 3.6 * f0 else 0.0 for x, f in zip(l['amp'], l['freq'])]
    t['layers'] = t['articulations']['head']['layers']
    json.dump(t, open(_tmp, 'w'))
    d = E.ModalDrum(_tmp, variation=False, use_click=click, noise_mix=1.0 if noise else 0.0); d.strike(vel, art)
    qn, qb = [], []
    d.rng = Src(d.rng, qn); d.rngR = Mix(d.rngR, qn, RHO, RHO0); d.brng = Src(d.brng, qb); d.brngR = Mix(d.brngR, qb, RHOB, RHOB)
    L, R = [], []; N = int(n * SR); k = 0
    while k < N:
        qn.clear(); qb.clear(); b = min(4096, N - k); a, c = d.render2(b); L.append(a); R.append(c); k += b; d.rngR.t += b; d.brngR.t += b
    return np.concatenate(L), np.concatenate(R)

HPB = butter(2, 1000, 'high', fs=SR, output='sos'); SM3 = butter(1, 1 / (2 * np.pi * 0.003), fs=SR, output='sos')
SMENV = butter(1, 1 / (2 * np.pi * ENV_MS / 1000), fs=SR, output='sos'); SMG = butter(1, 1 / (2 * np.pi * GS_MS / 1000), fs=SR, output='sos')
BB = butter(4, [200, 12000], 'band', fs=SR, output='sos')
from scipy.signal import sosfilt_zi
def bb_energy(x): return float(np.sum(sosfilt(BB, x)[int(0.03 * SR):int(0.3 * SR)] ** 2))
def wires(h, pre, fw):
    w = 2 * np.pi * fw * np.linspace(0.85, 1.15, NW); z = 0.02; kc = (2 * np.pi * FC) ** 2; cc = 2 * 0.3 * np.sqrt(kc); dt = 1 / SR
    y = np.zeros(NW); v = np.zeros(NW); F = np.zeros(len(h)); hv = np.diff(h, prepend=0.0) * SR
    for i in range(len(h)):
        pen = h[i] - y
        fc = np.where(pen > 0, np.maximum(kc * pen + cc * (hv[i] - v), 0.0), 0.0)
        v += (-w * w * (y + pre) - 2 * z * w * v + fc) * dt; y += v * dt; F[i] = fc.sum() / NW
    b = sosfilt(HPB, F); return b, np.sqrt(sosfilt(SMENV, b * b)) + 1e-12
def smooth(L):
    x = min(L / RAMP, 1.0); return x * x * (3 - 2 * x)

class Snare:
    def __init__(s, on_p, tg_p):
        s.on = json.load(open(on_p)); s.tg = json.load(open(tg_p))
        a, b = render(s.on, 1.0, 'head', click=False, noise=False, low_only=True, n=0.3); s.hnorm = float(np.abs((a + b) / 2).max())
        s._r0 = {}
    def r0(s, vel, art):
        """the default's wires over its tones (200 Hz-12 kHz, 30-300 ms)"""
        if (vel, art) not in s._r0:
            T = render(s.on, vel, art, noise=False, n=0.4); N = render(s.on, vel, art, click=False, amps=False, n=0.4)
            s._r0[(vel, art)] = bb_energy((N[0] + N[1]) / 2) / bb_energy((T[0] + T[1]) / 2)
        return s._r0[(vel, art)]
    def h(s, m, vel, art, n):
        a, b = render(m, vel, art, click=False, noise=False, low_only=True, n=n); return (a + b) / 2 / s.hnorm
    def gains(s, L, vel, art, n, k=None, NS=None, T=None):
        """G(t), fill(t) and k for a loose hit (L > 0); NS the shaped wires' noise, T the tones (for k)."""
        m = head_model(s.on, s.tg, HU * L, L); h = s.h(m, vel, art, n); pre, fw = PRE_FIT * (1 - L / GAP), FW * (1 - SLACK * L)
        b, Eb = wires(h, pre, fw); _, Ef = wires(h, PRE_FIT, FW); w = smooth(L)
        x = np.clip(Eb / Ef, 0, 30) ** w; g = sosfilt(SMG, x, zi=sosfilt_zi(SMG))[0]
        if k is None:
            target = s.r0(vel, art) * 10 ** (XDB * L / 10)
            k = float(np.sqrt(target * bb_energy((T[0] + T[1]) / 2) / bb_energy((NS[0] + NS[1]) / 2 * g)))
        Es = np.clip(sosfilt(SM3, x * k * 10 ** (-XDB * L / 20)), 0, 1)
        return k * g, w * (1 - Es), k, m
    def hit(s, knob, vel, art, n=2.0, ktab=None):
        if knob <= V0:
            sv = float(np.interp(FIT_T * knob / V0, TAB, np.linspace(0, 0.5, len(TAB)))); return render(tight_model(s.on, s.tg, sv), vel, art, n=n)
        L = (knob - V0) / (1 - V0); k = ktab_lookup(ktab, art, vel, L) if ktab else None
        m = head_model(s.on, s.tg, HU * L, L)
        NS = render(m, vel, art, click=False, amps=False, n=n); T = render(m, vel, art, noise=False, n=n)
        G, fill, k, m = s.gains(L, vel, art, int(n * SR) / SR, k=k, NS=NS, T=T)
        NO = render(s.tg, vel, art, click=False, amps=False, n=n)
        return T[0] + NS[0] * G + NO[0] * fill, T[1] + NS[1] * G + NO[1] * fill
def ktab_lookup(tab, art, vel, L):
    K = np.array(tab[art]); vi = np.interp(vel, VELS[::-1], np.arange(7)[::-1]); li = L * 10
    i0, j0 = min(int(vi), 5), min(int(li), 9); fv, fl = vi - i0, li - j0
    lk = np.log(K); return float(np.exp((1 - fv) * ((1 - fl) * lk[i0, j0] + fl * lk[i0, j0 + 1]) + fv * ((1 - fl) * lk[i0 + 1, j0] + fl * lk[i0 + 1, j0 + 1])))

# ---- V3 (Kris, 2026-12-23)
HU3, XDB3, SPLIT = 1.0, 0.0, (1000.0, 3000.0)
KNOBS = [0.0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15] + [V0 + (1 - V0) * L for L in LS[1:]]   # the level table's knob points
from scipy.signal import bilinear_zpk, zpk2sos
def _kweight():
    """ITU-R BS.1770's K weighting at SR: its high shelf and high pass (their 48 kHz biquads' analog designs)"""
    import scipy.signal as sg
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K = np.tan(np.pi * f0 / SR); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b1 = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]; a1 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    f0, Q = 38.13547087602444, 0.5003270373238773; K = np.tan(np.pi * f0 / SR)
    a2 = [1, 2 * (K * K - 1) / (1 + K / Q + K * K), (1 - K / Q + K * K) / (1 + K / Q + K * K)]; b2 = [1, -2, 1]
    return np.array([b1 + a1, b2 + a2])
KW = _kweight()
def loudness(x):
    """K-weighted energy over the hit's first 0.4 s, both channels"""
    n = int(0.4 * SR); return float(sum(np.sum(sosfilt(KW, c[:n]) ** 2) for c in x))
def wlow(lo, hi):
    fc = np.sqrt(lo * hi); return float(np.clip(np.log(SPLIT[1] / fc) / np.log(SPLIT[1] / SPLIT[0]), 0, 1))
def scaled(m, f):
    """the model's noise bands x f(their low weight)"""
    m = copy.deepcopy(m)
    for A in m['articulations'].values():
        for l in A['layers']:
            for b in l['noise'] + l.get('noise_r', []): b['peak_rms'] *= f(wlow(b['lo'], b['hi']))
    return m
class Snare3(Snare):
    # rim shots go from the wires-on to the wires-off rim shot (Kris, 2026-12-24): the main Snare's rim table (its k) was
    # made with this; the plugin now crossfades the main Snare's two models and takes only k from it
    morph_arts = ('rim',)
    def __init__(s, on_p, tg_p, off_p, cap=True):
        import target_cap
        super().__init__(on_p, tg_p)
        s.off = json.load(open(off_p))
        if cap: s.tg = target_cap.fix_rim_top(target_cap.cap_target(s.tg, s.off))   # the copper's target is its wires-off model itself: no cap
        s._r0hi, s._l0 = {}, {}
    def post(s, x, m, vel, art, n, L):
        """a hit after it is made from model m at L (the copper's choke, copper_wires.py); here as it is"""
        return x
    def base(s, vel, art, n):
        """the default's hit, for the level"""
        return s.post(render(s.on, vel, art, n=n), s.on, vel, art, n, 0.0)
    def r0hi(s, vel, art):
        """the default's rattle over its tones (200 Hz-12 kHz, 30-300 ms)"""
        if (vel, art) not in s._r0hi:
            T = render(s.on, vel, art, noise=False, n=0.4); N = render(scaled(s.on, lambda w: 1 - w), vel, art, click=False, amps=False, n=0.4)
            s._r0hi[(vel, art)] = bb_energy((N[0] + N[1]) / 2) / bb_energy((T[0] + T[1]) / 2)
        return s._r0hi[(vel, art)]
    def raw(s, knob, vel, art, n=2.0, k=None):
        """a hit before its level gain; and the k it used"""
        if knob <= V0:
            sv = float(np.interp(FIT_T * knob / V0, TAB, np.linspace(0, 0.5, len(TAB)))); mt = tight_model(s.on, s.tg, sv)
            return s.post(render(mt, vel, art, n=n), mt, vel, art, n, 0.0), 1.0, render(mt, vel, art, noise=False, amps=False, n=n)
        L = (knob - V0) / (1 - V0); m = head_model(s.on, s.tg, HU3 * L, L)
        T = render(m, vel, art, noise=False, n=n); NShi = render(scaled(m, lambda w: 1 - w), vel, art, click=False, amps=False, n=n)
        NSlo = render(scaled(m, lambda w: w), vel, art, click=False, amps=False, n=n)
        # the contact: as K (the head's motion from this head, the wires' preload and springs loosened)
        h = s.h(m, vel, art, int(n * SR) / SR); b, Eb = wires(h, PRE_FIT * (1 - L / GAP), FW * (1 - SLACK * L)); _, Ef = wires(h, PRE_FIT, FW)
        w = smooth(L); x = np.clip(Eb / Ef, 0, 30) ** w; g = sosfilt(SMG, x, zi=sosfilt_zi(SMG))[0]
        if k is None:
            k = float(np.sqrt(s.r0hi(vel, art) * 10 ** (XDB3 * L / 10) * bb_energy((T[0] + T[1]) / 2) / bb_energy((NShi[0] + NShi[1]) / 2 * g)))
        fill = w * (1 - np.clip(sosfilt(SM3, x * k * 10 ** (-XDB3 * L / 20)), 0, 1))
        NO = render(s.tg, vel, art, click=False, amps=False, n=n); NOlo = render(scaled(s.tg, lambda w_: w_), vel, art, click=False, amps=False, n=n)
        C = render(m, vel, art, noise=False, amps=False, n=n)   # the stick's transient (click, pulses, burst): no level gain
        if art in getattr(s, 'morph_arts', ()):
            # the rim shot (Kris, 2026-12-24: "The rim sits ABOVE the wires on a real drum, the blend should be from wires on
            # rimshot to wires off rimshot"): the wires' whole sound fades as they loosen, the wires-off drum's noise comes in;
            # fully loose is the wires-off rim shot
            return s.post(tuple(T[c] + (NShi[c] * k * g + NSlo[c]) * (1 - L) + NO[c] * L for c in (0, 1)), m, vel, art, n, L), k, C
        return s.post(tuple(T[c] + NShi[c] * k * g + NSlo[c] * (1 - L) + NOlo[c] * L + (NO[c] - NOlo[c]) * fill for c in (0, 1)), m, vel, art, n, L), k, C
    def hit(s, knob, vel, art, n=2.0, tab=None):
        k = lvl = None
        if tab and knob > V0: k = ktab_lookup(tab['k'], art, vel, (knob - V0) / (1 - V0))
        if tab: lvl = lvl_lookup(tab['lvl'], art, vel, knob)
        x, k, C = s.raw(knob, vel, art, n=n, k=k)
        if lvl is None:
            if (vel, art) not in s._l0: s._l0[(vel, art)] = loudness(s.base(vel, art, 0.5))
            lvl = level_gain(x, C, s._l0[(vel, art)])
        return tuple(C[c] + (x[c] - C[c]) * lvl for c in (0, 1))
def level_gain(x, C, l0):
    """the gain on everything but the stick's transient C (Kris, 2026-12-23: the rim shot's crack lost loose, as the level
    table turned the whole hit down) that brings the hit's loudness to l0: the K-weighted energy over 0.4 s is quadratic in it"""
    n = int(0.4 * SR); a = b = c = 0.0
    for ch in (0, 1):
        kc = sosfilt(KW, C[ch][:n]); kd = sosfilt(KW, x[ch][:n] - C[ch][:n])
        a += float(np.sum(kc * kc)); b += float(np.sum(kc * kd)); c += float(np.sum(kd * kd))
    disc = b * b - c * (a - l0)
    g = (-b + np.sqrt(disc)) / c if disc > 0 else 0.05
    return float(np.clip(g, 0.05, 20.0))
def lvl_lookup(tab, art, vel, knob):
    """the level table's gain, bilinear in velocity and knob (in log), as the plugin's"""
    K = np.log(np.array(tab[art])); vi = np.interp(vel, VELS[::-1], np.arange(7)[::-1]); ki = np.interp(knob, KNOBS, np.arange(len(KNOBS)))
    i0, j0 = min(int(vi), 5), min(int(ki), len(KNOBS) - 2); fv, fk = vi - i0, ki - j0
    return float(np.exp((1 - fv) * ((1 - fk) * K[i0, j0] + fk * K[i0, j0 + 1]) + fv * ((1 - fk) * K[i0 + 1, j0] + fk * K[i0 + 1, j0 + 1])))

if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'table':
        S = Snare3(sys.argv[2], sys.argv[3], sys.argv[4]); arts = sys.argv[6].split(',') if len(sys.argv) > 6 else ARTS
        out = {'hnorm': S.hnorm, 'vels': VELS, 'Ls': LS, 'knobs': KNOBS, 'k': {}, 'lvl': {}}
        for art in arts:
            K_, G_ = [], []
            for vel in VELS:
                l0 = loudness(S.base(vel, art, 0.5)); krow, grow = [1.0], []
                for knob in KNOBS:
                    x, k, C = S.raw(knob, vel, art, n=0.65)
                    if knob > V0: krow.append(k)
                    grow.append(1.0 if knob == V0 else level_gain(x, C, l0))
                K_.append(krow); G_.append(grow)
                print(art, '%.3f' % vel, 'k', ' '.join('%.4g' % v for v in krow), '| lvl dB', ' '.join('%+.1f' % (20 * np.log10(v)) for v in grow), flush=True)
            out['k'][art] = K_; out['lvl'][art] = G_
        json.dump(out, open(sys.argv[5], 'w'), indent=1)
    elif cmd == 'sweep':
        S = Snare3(sys.argv[2], sys.argv[3], sys.argv[4]); art, lay, base = sys.argv[5], int(sys.argv[6]), sys.argv[7]
        tab = json.load(open(sys.argv[8])) if len(sys.argv) > 8 else None
        import soundfile as sf, subprocess
        vel = 1 - (lay - 1) / 6; steps = [0.0, 0.06, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0]
        H = [S.hit(v, vel, art, tab=tab) for v in steps] + [render(S.off, vel, art)]
        y = np.c_[np.concatenate([q[0] for q in H]), np.concatenate([q[1] for q in H])]
        np.save(base + '.npy', y); print('steps', steps, '+ wires off; peak %.2f' % np.abs(y).max())
