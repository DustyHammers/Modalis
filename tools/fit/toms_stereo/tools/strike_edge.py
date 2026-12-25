"""Prototype 7: as prototype 6 (the engine's strike model x the stick's contact time, into the tom's own high pitches at
its own recorded level), with the edge tones only in the head slots above 1 kHz that are silent in every layer of the
approved model (so the default hit cannot change), each ringing as the drum's top end rings at its pitch (the noise
layer's decay there, i.e. the recording's), at a level calibrated per 1/6-octave band so that, played alone, they hold
the approved model's energy in that band (tones and noise, no stick attack, 0-600 ms)."""
import sys, json, copy
sys.path.insert(0, '/home/claude/work/kit79/prototype')
import numpy as np, engine as E

FC0 = 1000.0
EDGES = 1000 * 2 ** (np.arange(0, 25) / 6)

def build(path, out):
    # the edge tones take the hoop slots (128 ..), silent in every head layer (the rim shot plays them from its own
    # table): each a copy of one of the head's own high slots (its pitch per layer and phase), ringing as the drum's
    # top end rings there (the noise layer's decay at that pitch, the recording's)
    m = json.load(open(path)); L = m['layers']; nl = len(L)
    F0 = np.array([l['freq'] for l in L]); A0 = np.array([l['amp'] for l in L])
    src = [k for k in range(128) if F0[:, k].min() > 1000]
    hoop = [k for k in range(128, F0.shape[1]) if A0[:, k].max() == 0]
    pairs = list(zip(hoop, src[:len(hoop)]))
    for Ls in [m['layers'], m['articulations']['head']['layers']]:
        for l in Ls:
            for h, k in pairs:
                l['freq'][h] = l['freq'][k]; l['phase'][h] = l['phase'][k]; l['glide_w'][h] = 0.0
                b = [b for b in l['noise'] if b['lo'] <= l['freq'][k] < b['hi']]
                l['decay'][h] = float(max(b[0]['decay'], 0.5)) if b else l['decay'][k]
    json.dump(m, open(out, 'w'))
    silent = [h for h, k in pairs]
    F = np.array([l['freq'] for l in m['layers']])
    # calibrate: the silent slots alone at amplitude 1 per layer, against the approved model (no attack) per band
    AE = np.zeros((nl, F.shape[1]))
    def band_e(y, lo, hi):
        s = y[:int(0.6 * E.SR)]; S = np.abs(np.fft.rfft(s)) ** 2; f = np.fft.rfftfreq(len(s), 1 / E.SR); return np.sum(S[(f >= lo) & (f < hi)])
    t = copy.deepcopy(m)
    for Ls in [t['layers'], t['articulations']['head']['layers']]:
        for l in Ls:
            l['amp'] = [1.0 if k in set(silent) else 0.0 for k in range(len(l['amp']))]
            for b in l['noise'] + l.get('noise_r', []): b['peak_rms'] = 0.0
    json.dump(t, open('/tmp/_cal7.json', 'w'))
    for i in range(nl):
        vel = 1 - i / (nl - 1)
        d = E.ModalDrum(out, variation=False, vel_range_db=30, use_click=False); d.strike(vel, 'head'); a, b_ = d.render2(int(0.7 * E.SR)); ref = (a + b_) / 2
        e = E.ModalDrum('/tmp/_cal7.json', variation=False, vel_range_db=30, use_click=False); e.strike(vel, 'head'); a, b_ = e.render2(int(0.7 * E.SR)); y = (a + b_) / 2
        Fi = F[i]
        for lo, hi in zip(EDGES[:-1], EDGES[1:]):
            ks = [k for k in silent if lo <= Fi[k] < hi]
            if not ks: continue
            ra, rb = band_e(ref, lo, hi), band_e(y, lo, hi)
            if rb > 0: AE[i, ks] = np.sqrt(ra / rb)
    return AE, len(silent)

class EdgeDrum(E.ModalDrum):
    EXP = 0.25
    def __init__(self, path, AE, **kw):
        super().__init__(path, **kw); self.AE = AE
    def contact(self, f, r):
        k = ((1 - min(r, 0.97) ** 2) / (1 - self.r0 ** 2)) ** self.EXP
        return np.sqrt((1 + (f / FC0) ** 4) / (1 + (f / (FC0 / k)) ** 4))
    def Gk(self, r, F):
        s = self.strike_pos; self.strike_pos = r; g = self._strike_gain(); self.strike_pos = s
        g = np.ones(len(F)) if np.isscalar(g) else np.abs(g)
        return g * self.contact(F, r)
    def strike(self, vel, art='head'):
        super().strike(vel, art)
        if art != 'head': return
        v = float(np.clip(vel, 0, 1)); i, i2, fr = self._interp(v); F = self.F
        Gr = self.Gk(self.strike_pos, F); Gd = np.maximum(np.maximum(self.Gk(self.r0 + 0.045, F), self.Gk(self.r0 - 0.045, F)), 1.0)
        gain = 10 ** (-self.vrange * (1 - v) ** 1.3 / 20)
        ae = np.exp((1 - fr) * np.log(self.AE[i] + 1e-12) + fr * np.log(self.AE[i2] + 1e-12)); ae[(self.AE[i] == 0) | (self.AE[i2] == 0)] = 0
        ph = self.P[i] if fr < 0.5 else self.P[i2]
        self.z = self.z + gain * ae * np.maximum(Gr - Gd, 0.0) * np.exp(1j * ph)

class SmoothEdgeDrum(EdgeDrum):
    """as EdgeDrum, but the contact shortens evenly across the head: the edge tones come in in proportion to how far
    the stick is past the dead zone, toward 0.95, with the edge's contact spectrum (fc = FC0 / KEDGE); the engine's
    mode-shape gain not multiplied in again"""
    KEDGE = 0.8
    def strike(self, vel, art='head'):
        E.ModalDrum.strike(self, vel, art)
        if art != 'head': return
        r0 = self.r0; w = float(np.clip((self.strike_pos - (r0 + 0.045)) / (0.95 - (r0 + 0.045)), 0.0, 1.0))
        if w <= 0: return
        v = float(np.clip(vel, 0, 1)); i, i2, fr = self._interp(v); F = self.F
        c = np.sqrt((1 + (F / FC0) ** 4) / (1 + (F / (FC0 / self.KEDGE)) ** 4)) - 1.0
        gain = 10 ** (-self.vrange * (1 - v) ** 1.3 / 20)
        ae = np.exp((1 - fr) * np.log(self.AE[i] + 1e-12) + fr * np.log(self.AE[i2] + 1e-12)); ae[(self.AE[i] == 0) | (self.AE[i2] == 0)] = 0
        ph = self.P[i] if fr < 0.5 else self.P[i2]
        self.z = self.z + gain * ae * w * np.maximum(c, 0.0) * np.exp(1j * ph)

class EvenEdgeDrum(EdgeDrum):
    """the edge tones in proportion to how far the stick is past the dead zone (w, 0 .. 1 at 0.95), at S times their
    recorded level, weighted by the edge contact's spectrum normalised at 3 kHz (at most 1.5)"""
    KEDGE = 0.7; S = 2.0
    def strike(self, vel, art='head'):
        E.ModalDrum.strike(self, vel, art)
        if art != 'head': return
        r0 = self.r0; w = float(np.clip((self.strike_pos - (r0 + 0.045)) / (0.95 - (r0 + 0.045)), 0.0, 1.0))
        if w <= 0: return
        v = float(np.clip(vel, 0, 1)); i, i2, fr = self._interp(v); F = self.F
        cf = lambda f: np.sqrt((1 + (f / FC0) ** 4) / (1 + (f / (FC0 / self.KEDGE)) ** 4)) - 1.0
        c = np.clip(np.maximum(cf(F), 0) / cf(3000.0), 0, 1.5)
        gain = 10 ** (-self.vrange * (1 - v) ** 1.3 / 20)
        ae = np.exp((1 - fr) * np.log(self.AE[i] + 1e-12) + fr * np.log(self.AE[i2] + 1e-12)); ae[(self.AE[i] == 0) | (self.AE[i2] == 0)] = 0
        ph = self.P[i] if fr < 0.5 else self.P[i2]
        self.z = self.z + gain * ae * w * self.S * c * np.exp(1j * ph)

class EvenEdgeShortDrum(EvenEdgeDrum):
    """EvenEdgeDrum, and toward the rim the low modes (the main note's cluster and the modes up to 3.6x it) ring
    shorter: their decay rate x (1 + ALPHA w), the same w (0 at and round the default, 1 at 0.95); their starting
    level, and so the hit's tone at its onset, as before"""
    ALPHA = 0.8
    def strike(self, vel, art='head'):
        super().strike(vel, art)
        if art != 'head': return
        w = float(np.clip((self.strike_pos - (self.r0 + 0.045)) / (0.95 - (self.r0 + 0.045)), 0.0, 1.0))
        if w <= 0: return
        low = self.F < 3.6 * self.f_main
        self.D = self.D.copy(); self.D[low] = self.D[low] * (1 + self.ALPHA * w)
