"""Strike position by frequency for the snares, then the toms, the octobans and the roto-toms (Kris, 2026-12-29), as
run. The tables: plugin/dsp/StrikeShapes.h. The other drums (EDGE_CAL_SET=others; Kris: "We need to look at adding toms
and other drums"): their rules at OTHERS below.

Kris: "The attached is a different snare recording but has true edge hits. I want to try and use this to first refine
our snares"; "the edge hits can get to quiet compared with head. Note that the recording here is head center as
well"; on the first tables, "Now and new sound horrible on all of them honestly" (boxy, harsh, too wide: the level
had been kept by lifting every band); on the second, "Sound character at lower velocities is better, At higher
velocities edge hits sound more and more like head hits. Try bringing the character closer to the lower velocity
sound, using level to differentiate the velocities, overall higher velocities do need to come down in level as
compared to head".

The recording (rec.json, numbers only): another snare (not modelled), 6 centre hits and 6 edge hits, softest first,
4.8 s apart, wires on and off (48 kHz, 24-bit stereo). Measured per octave band (125 Hz - 16 kHz): the body (20-200 ms),
the tail (0.2-0.6 s), the late ring (0.6-1.5 s), the width, the level (the first 300 ms), each hit's floor.

Each snare model (wires on and off its own) gets a table of each band's change toward the edge (0.95) and the centre
(0), by velocity, and the edge's ring. The tables' targets, from the centre to the edge:
  - second tables: the recording's change by band, the edge within LEVEL_DB of the centre (the low end's drop eased,
    or the whole change brought down), and from 500 Hz up the edge dying away (body -> tail) as the recording's edge,
    never slower than the model's own; the low end keeps its own ring. Their measure is heard.json (Kris heard them).
  - the tables in the plugin (EDGE_CAL_HEARD=heard.json): heard.json's change up to SHAPE_VEL as it is; above it,
    the change at SHAPE_VEL, brought down to LEVEL_DB .. LEVEL_HARD_DB (a flat step, so the character holds and
    the level sets the velocity). The ring as the second tables.
From r0 (the default 0.35) to the edge (1 - S0) of the target, to the centre -S0 of it. Each round builds the plugin
with the tables, measures them (ours) and corrects them (tables); about six rounds converge (bands within 0.5 dB).

  edge_cal.py rec DIR OUT.json                     the recording's measure (DIR: the six wav files)
  edge_cal.py ours HOSTTEST OUT.json               each snare model at the centre, r0 and the edge, each velocity
  edge_cal.py tables REC.json BASE.json OUT_DIR [ACHIEVED.json PREV.json]
                                                   the tables (OUT_DIR/StrikeShapes.h, OUT_DIR/tables.json): first from
                                                   the models without tables (BASE), then corrected from a build's
                                                   measure (ACHIEVED) with the tables it had (PREV)
  edge_cal.py report REC.json OURS.json [TABLES.json]   level, band error, ring and width against the target
"""
import sys, os, json, wave, subprocess, tempfile
import numpy as np
from concurrent.futures import ThreadPoolExecutor

SR = 48000
BANDS = [125, 250, 500, 1000, 2000, 4000, 8000, 16000]
VELS = [1, 20, 40, 64, 90, 127]
BODY = (0.02, 0.2)
S0 = 0.15          # r0 (0.35) is this share of the way from the centre to the edge (the main mode's drop there, in dB)
LEVEL_DB = -2.0    # the edge hit this far under the centre's (the first 300 ms; Kris: the recording's 4-7 dB is too
                   # quiet) up to SHAPE_VEL, then down to LEVEL_HARD_DB at 127 (Kris: "overall higher velocities do need
                   # to come down in level as compared to head"): the recording's change by band, its low end's drop
                   # eased, or its rises cut, to keep to it
LEVEL_HARD_DB = -5.0
SHAPE_VEL = 50     # above it, the edge keeps the recording's change at SHAPE_VEL (Kris, 2026-12-29: "At higher
                   # velocities edge hits sound more and more like head hits. Try bringing the character closer to the
                   # lower velocity sound, using level to differentiate the velocities")


def level_target():
    v = np.array(VELS, float)
    return np.where(v <= SHAPE_VEL, LEVEL_DB, LEVEL_DB + (LEVEL_HARD_DB - LEVEL_DB) * (v - SHAPE_VEL) / (127 - SHAPE_VEL))
STEP = 0.7         # each round's share of the bands' remaining shape error, smoothed across neighbouring bands; the
                   # level is set apart, exactly, by one flat step (edge and centre tables, every band)
# each snare model: its type, its Snares switch, the recording's wires
SNARES = [('snare1', 'snare1', 1), ('snare2', 'snare1', 0), ('snare4', 'snare4', 1), ('snare4_off', 'snare4', 0),
          ('snare3', 'snarepic', 1), ('snare3_off', 'snarepic', 0), ('snarecu', 'snarecu', 1), ('snarecu_off', 'snarecu', 0)]
# the other drums with a head to strike (Kris, 2026-12-29: "We need to look at adding toms and other drums"): no wires,
# their target from the recording's wires-off edge (the drum without wires); their derived sizes (the 8" and 12"-14"
# floor toms, the 6", 14" and 16" roto-toms) play these models and their tables
# (not the gong drum: its edge as approved, version D, 2026-12-22, its whole hit quieter toward the rim)
OTHERS = [(k, k, None) for k in ('tom1', 'tom2', 'tom3', 'tom4', 'tom5', 'tom6', 'tom15',
                                  'octo1', 'octo2', 'octo3', 'octo4', 'roto8', 'roto10', 'roto12')]
# the other drums' tables kept gentle (the first try's boosts reached +18 dB and spiked the stick's attack; the
# second's flat level step lifted every band, the mids to +12 dB over the centre, and the edge's ring came out wide):
#   - the recording's change read relative to the fundamental: a band at f takes the recording's change at
#     f * REC_F0 / f_main (the model's main mode, its bake's f_main); the 125 Hz band, which also holds everything
#     under it, takes the fundamental's change when the drum's fundamental is under 125 Hz
#   - the level as the snares': the drops eased (never past 0) or the whole change brought down
#   - the centre side untouched (the centre hit as the model's, bit for bit): the whole change on the edge side
#   - the edge within OTHER_EDGE_DB, smoothed over three bands, 8 and 16 kHz following 4 kHz; their own ring
REC_F0 = 204.0     # the recording's fundamental (its centre hits, wires off: the strongest peak, 203.6-203.8 Hz)
OTHER_EDGE_DB = (-12.0, 9.0)
MODELS = SNARES + OTHERS
SET = {'snares': SNARES, 'others': OTHERS}.get(os.environ.get('EDGE_CAL_SET', ''), MODELS)   # the models a round works on


def bandlev(y, t0, t1):
    seg = y[int(t0 * SR):int(t1 * SR)].mean(1)
    N = 1 << int(np.ceil(np.log2(max(len(seg), 2048))))
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N)) ** 2
    f = np.fft.rfftfreq(N, 1 / SR)
    return np.array([10 * np.log10(S[(f >= c / np.sqrt(2)) & (f < c * np.sqrt(2))].sum() + 1e-30) for c in BANDS])


def t30(y, t0=0.03, t1=1.2):
    """per band: the ring time to -30 dB from its level's slope (10 ms frames) between t0 and t1, or until 35 dB down"""
    m = y.mean(1); N = len(m); F = np.fft.rfft(m); f = np.fft.rfftfreq(N, 1 / SR); out = []
    for c in BANDS:
        b = np.fft.irfft(F * ((f >= c / np.sqrt(2)) & (f < c * np.sqrt(2))), N)
        fr = int(0.01 * SR)
        e = 10 * np.log10(np.array([np.mean(b[i:i + fr] ** 2) for i in range(0, N - fr, fr)]) + 1e-30)
        seg = e[int(t0 / 0.01):int(t1 / 0.01)]
        cut = np.nonzero(seg < seg[0] - 35)[0]
        if len(cut) and cut[0] > 3: seg = seg[:cut[0]]
        s = np.polyfit(np.arange(len(seg)) * 0.01, seg, 1)[0]
        out.append(30 / -s if s < 0 else 10.0)
    return np.array(out)


def level(y):
    return 10 * np.log10(np.mean(y[:int(0.3 * SR)] ** 2) + 1e-30)


TAIL = (0.2, 0.6)
LATE = (0.6, 1.5)
DAMP_FROM = 2      # the bands from 500 Hz up die away at the edge as the recording's edge does (never slower than the
                   # model's own); 125 and 250 Hz keep their own ring
FLOOR_DB = 15      # a band's ring is taken from the recording only where its edge tail is this far over the floor


def width(y, t0, t1):
    s = y[int(t0 * SR):int(t1 * SR)]
    M = (s[:, 0] + s[:, 1]) / 2; S = (s[:, 0] - s[:, 1]) / 2
    return 10 * np.log10(np.mean(S ** 2) / (np.mean(M ** 2) + 1e-30) + 1e-30)


def measure(y):
    return {'body': bandlev(y, *BODY).tolist(), 'tail': bandlev(y, *TAIL).tolist(), 'late': bandlev(y, *LATE).tolist(),
            'level': level(y), 'peak': 20 * np.log10(np.abs(y).max() + 1e-15), 't30': t30(y).tolist(),
            'width': [width(y, *BODY), width(y, *TAIL), width(y, *LATE)]}


def read24(p):
    w = wave.open(p); n = w.getnframes(); ch = w.getnchannels(); raw = w.readframes(n); w.close()
    assert w.getsampwidth() == 3 and w.getframerate() == SR
    b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
    x = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
    x = np.where(x >= 1 << 23, x - (1 << 24), x) / float(1 << 23)
    return x.reshape(-1, ch).astype(float)


def hits(x, n=6, gap=4.8, first=4.8):
    out = []
    for k in range(n):
        a = int((first + k * gap - 0.3) * SR); seg = x[a:a + SR]; m = np.abs(seg).max(1)
        i = int(np.argmax(m > m.max() * 10 ** (-40 / 20)))
        s = a + max(i - int(0.0005 * SR), 0)
        out.append(x[s:s + 4 * SR])
    return out


def cmd_rec(d, out):
    res = {}
    for w, tag in ((1, 'On'), (0, 'Off')):
        files = os.listdir(d)
        pick = lambda kind: os.path.join(d, next(f for f in files if f.endswith('%s Wires %s.wav' % (kind, tag))))
        xh = read24(pick('Head'))
        H = hits(xh); E = hits(read24(pick('Edge')))
        fl = xh[int(0.5 * SR):int(2.2 * SR)]   # before the first hit
        res[str(w)] = [{'centre': measure(h), 'edge': measure(e)} for h, e in zip(H, E)]
        res['floor' + str(w)] = {'tail': bandlev(fl, 0.0, 1.7).tolist()}
    json.dump(res, open(out, 'w'), indent=1)


def render(ht, t, wires, vel, pos):
    p = {'snare_buzz': 0.0, 'x_hit_variation': 0.0, 'x_strike_pos': pos, 'x_pan': 0.0}
    if wires is not None: p['x_snares'] = wires
    js = {'add_drums': [[t, 'x']], 'events': [[0.05, 'x', vel]], 'duration': 4.1, 'sample_rate': SR, 'block': 512, 'params': p}
    d = tempfile.mkdtemp(dir='/tmp'); s = os.path.join(d, 's.json'); json.dump(js, open(s, 'w'))
    subprocess.run([ht, 'render', s, os.path.join(d, 't.wav'), '--raw', os.path.join(d, 'm.f32')], check=True, capture_output=True)
    x = np.fromfile(os.path.join(d, 'm.f32'), np.float32).astype(float)
    for f in os.listdir(d): os.remove(os.path.join(d, f))
    os.rmdir(d)
    n = len(x) // 2; y = np.stack([x[:n], x[n:]], 1)
    m = np.abs(y).max(1); i = int(np.argmax(m > m.max() * 1e-2))
    return y[max(i - 24, 0):]


def cmd_ours(ht, out):
    jobs = [(key, t, w, v, p) for key, t, w in SET for v in VELS for p in (0.0, 0.35, 0.95)]
    with ThreadPoolExecutor(6) as ex:
        ms = list(ex.map(lambda a: measure(render(ht, a[1], a[2], a[3], a[4])), jobs))
    res = {}
    for (key, t, w, v, p), m in zip(jobs, ms):
        res.setdefault(key, {}).setdefault(str(v), {})['%.2f' % p] = m
    json.dump(res, open(out, 'w'), indent=1)


def rec_fit(rec, ours_key, wires):
    """the recording's centre-to-edge change at the table's velocities: each hit placed at the velocity where the
    model's centre hit is as far under its hardest as the recorded centre hit is under its hardest; per band a line
    in velocity through the hits inside the model's range"""
    template = wires is None   # a drum without wires: the recording's wires-off edge at SHAPE_VEL at every velocity
    if template: wires = 0
    R = rec[str(wires)]
    lv = np.array([h['centre']['level'] for h in R]); lv -= lv[-1]
    ol = np.array([ours_key[str(v)]['0.00']['level'] for v in VELS]); ol -= ol[-1]
    vh = np.interp(lv, ol, VELS, left=np.nan)   # ours rises with velocity
    use = ~np.isnan(vh)
    d = np.array([np.array(h['edge']['body']) - np.array(h['centre']['body']) for h in R])
    dl = np.array([h['edge']['level'] - h['centre']['level'] for h in R])
    x = vh[use] / 127.0
    xv = np.clip(np.minimum(np.array(VELS), SHAPE_VEL) / 127.0, x.min(), x.max())   # held past the hits the model can
    # play (no guessing), and above SHAPE_VEL
    if template: xv = np.full(len(VELS), np.clip(SHAPE_VEL / 127.0, x.min(), x.max()))
    fit = np.array([np.polyval(np.polyfit(x, d[use, b], 1), xv) for b in range(len(BANDS))]).T
    lfit = np.polyval(np.polyfit(x, dl[use], 1), xv)
    # how far each band falls from the body to the tail at the edge (hits 3-6), and where that can be read
    fall = np.array([np.array(h['edge']['tail']) - np.array(h['edge']['body']) for h in R[2:]]).mean(0)
    over = np.array([np.array(h['edge']['tail']) for h in R[2:]]).mean(0) - np.array(rec['floor' + str(wires)]['tail'])
    ok = (np.arange(len(BANDS)) >= DAMP_FROM) & (over >= FLOOR_DB)
    return fit, lfit, (fall, ok), vh


ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'))


def f_main(key):
    """the model's main mode (its bake's f_main)"""
    return float(json.load(open(os.path.join(ROOT, 'resources', 'bake', key + '.bake.json')))['f_main'])


def relative(fit, key):
    """the recording's change by band read relative to the fundamental: the band at f takes the change at
    f * REC_F0 / f_main (log frequency, the ends held); under a fundamental below 125 Hz the 125 Hz band takes the
    fundamental's"""
    f0 = f_main(key); lb = np.log2(np.array(BANDS, float))
    q = lb + np.log2(REC_F0 / f0)
    if f0 < BANDS[0]: q[0] = np.log2(REC_F0)
    return np.array([np.interp(q, lb, row) for row in fit])


def ease(fit, F):
    """the other drums' level: F > 0 eases each drop by up to F dB (never into a rise), F < 0 brings the whole
    change down"""
    up = np.maximum(F, 0.0)[:, None]; dn = np.minimum(F, 0.0)[:, None]
    return np.minimum(fit + up, np.maximum(fit, 0.0)) + dn


LOW = 2            # the low bands (125, 250 Hz): their drop eased to keep the edge within LEVEL_DB of the centre


def target(fit, F):
    """F per velocity: > 0 eases the low end's drop by up to F dB (never past level); < 0 brings the whole change
    down by -F dB (its shape kept, Kris: "using level to differentiate the velocities")"""
    Rt = fit.copy()
    up = np.maximum(F, 0.0)[:, None]; dn = np.minimum(F, 0.0)[:, None]
    Rt[:, :LOW] = np.minimum(fit[:, :LOW] + up, np.maximum(fit[:, :LOW], 0.0))
    return Rt + dn


def smooth(e):
    k = np.array([0.15, 0.7, 0.15]); out = np.empty_like(e)
    for i in range(e.shape[-1]):
        lo, hi = max(i - 1, 0), min(i + 2, e.shape[-1])
        w = k[lo - i + 1:hi - i + 1]
        out[..., i] = (e[..., lo:hi] * w).sum(-1) / w.sum()
    return out


def smooth3(e):
    k = np.array([0.25, 0.5, 0.25]); out = np.empty_like(e)
    for i in range(e.shape[-1]):
        lo, hi = max(i - 1, 0), min(i + 2, e.shape[-1])
        w = k[lo - i + 1:hi - i + 1]
        out[..., i] = (e[..., lo:hi] * w).sum(-1) / w.sum()
    return out


def change(o, key, a, b, what):
    return np.array([np.array(o[key][str(v)][a][what]) - np.array(o[key][str(v)][b][what]) for v in VELS])


def edgefall(o, key):
    """the model's edge hit: each band's fall from the body to the tail, velocity 40 up"""
    return np.array([np.array(o[key][str(v)]['0.95']['tail']) - np.array(o[key][str(v)]['0.95']['body']) for v in VELS[2:]]).mean(0)


def damp(Er, fall_rec, ok, fall_got):
    """the edge ring table's step: where the model's edge falls less than the recording's edge (rings longer), a
    quicker decay; never slower than the model's own (0)"""
    Er = np.array(Er, float)
    for b in range(len(BANDS)):
        if not ok[b]: Er[b] = 0.0; continue
        r = fall_rec[b] / min(fall_got[b], -1.0)   # > 1: the model rings longer
        Er[b] = min(0.0, Er[b] - STEP * np.log(max(r, 1e-3)))
    return np.clip(Er, -np.log(3), 0.0)


HEARD = os.environ.get('EDGE_CAL_HEARD')   # a measure (ours) of the tables Kris heard: its centre-to-edge change up to
                                           # SHAPE_VEL is the target, above it the change at SHAPE_VEL moved to the
                                           # level target (Kris, 2026-12-29: "Sound character at lower velocities is
                                           # better ... bringing the character closer to the lower velocity sound")


def heard_target(key):
    h = json.load(open(HEARD))
    g = change(h, key, '0.95', '0.00', 'body')
    lv = np.array([h[key][str(v)]['0.95']['level'] - h[key][str(v)]['0.00']['level'] for v in VELS])
    v = np.array(VELS, float); i = np.searchsorted(v, SHAPE_VEL); f = (SHAPE_VEL - v[i - 1]) / (v[i] - v[i - 1])
    g50 = (1 - f) * g[i - 1] + f * g[i]; l50 = (1 - f) * lv[i - 1] + f * lv[i]
    T = g.copy()
    for r, vv in enumerate(VELS):
        if vv > SHAPE_VEL: T[r] = g50 + (level_target()[r] - l50)
    return T


def cmd_tables(recp, basep, outd, achp=None, prevp=None):
    """Target from the centre to the edge, per band and velocity: the recording's change; the low bands' drop eased
    (never deepened, never a rise) only as far as keeps the edge within LEVEL_DB of the centre. The tables: from r0 to
    the edge (1 - S0) of it, to the centre -S0 of it; the edge's ring from DAMP_FROM up as the recording's edge, never
    slower than the model's own."""
    rec = json.load(open(recp)); base = json.load(open(basep))
    ach = json.load(open(achp)) if achp else None; prev = json.load(open(prevp)) if prevp else None
    tabs = {}
    for key, t, w in MODELS:
        if (key, t, w) not in SET:   # not this round's: as it was
            tabs[key] = prev[key]; continue
        fit, lfit, (fall_rec, ok), vh = rec_fit(rec, base[key], w)
        if w is None:
            # the other drums (OTHERS): the recording's wires-off change relative to the fundamental, the level as the
            # snares' (the drops eased or the whole brought down), all of it on the edge side, the centre untouched
            fit = relative(fit, key)
            C = np.zeros((len(VELS), len(BANDS)))
            if prev is None or key not in prev:
                F = level_target() - lfit
                Rt = ease(fit, F)
                E = Rt - change(base, key, '0.95', '0.00', 'body')
            else:
                P = prev[key]
                got = np.array([ach[key][str(v)]['0.95']['level'] - ach[key][str(v)]['0.00']['level'] for v in VELS])
                Fp = np.array(P['F']); err = level_target() - got
                b = 10 ** (np.array([ach[key][str(v)]['0.95']['body'] for v in VELS]) / 10)
                shd = (b * (fit < 0)).sum(1) / b.sum(1)   # the drops' share of the edge's energy
                sh = np.maximum(np.where(Fp + err > 0, shd, 1.0), 0.2)
                F = Fp + STEP * err / sh
                Rt = ease(fit, F)
                E = np.array(P['edgeDb']) + STEP * smooth3(Rt - change(ach, key, '0.95', '0.00', 'body'))
            E = smooth3(E)
            E[:, 6:] = E[:, 5:6]
            E = np.clip(E, *OTHER_EDGE_DB)
            Er = np.zeros(len(BANDS)); Cr = np.zeros(len(BANDS))
            tabs[key] = {'F': F.tolist(), 'edgeDb': E.tolist(), 'centreDb': C.tolist(), 'edgeRing': Er.tolist(),
                         'centreRing': Cr.tolist(), 'target': Rt.tolist(), 'fallRec': fall_rec.tolist(),
                         'fallOk': ok.tolist(), 'recVel': vh.tolist(), 'fMain': f_main(key)}
            continue
        if prev is None or key not in prev:
            F = level_target() - lfit                 # first guess: the recording's level shortfall
            Rt = target(fit, F)
            E = (1 - S0) * Rt - change(base, key, '0.95', '0.35', 'body')
            C = -S0 * Rt - change(base, key, '0.00', '0.35', 'body')
            Er = damp(np.zeros(len(BANDS)), fall_rec, ok, edgefall(base, key))
        else:
            P = prev[key]
            got = np.array([ach[key][str(v)]['0.95']['level'] - ach[key][str(v)]['0.00']['level'] for v in VELS])
            Fp = np.array(P['F']); err = level_target() - got
            # the share of the edge's energy the step moves: the low bands when easing, the rising bands when cutting
            b = 10 ** (np.array([ach[key][str(v)]['0.95']['body'] for v in VELS]) / 10)
            shl = b[:, :LOW].sum(1) / b.sum(1)
            sh = np.maximum(np.where(Fp + err > 0, shl, 1.0), 0.2)   # easing: the low bands' share; down: all of it
            F = Fp + STEP * err / sh
            Rt = target(fit, F)
            if HEARD:
                # the heard change; above SHAPE_VEL also a flat step to the level target (the attack counts in the
                # level, so the body's shape alone does not set it)
                F = np.where(np.array(VELS) > SHAPE_VEL, np.array(P['F']) + STEP * err, 0.0)
                Rt = heard_target(key) + F[:, None]
            E = np.array(P['edgeDb']) + STEP * smooth((1 - S0) * Rt - change(ach, key, '0.95', '0.35', 'body'))
            C = np.array(P['centreDb']) + STEP * smooth(-S0 * Rt - change(ach, key, '0.00', '0.35', 'body'))
            Er = damp(P['edgeRing'], fall_rec, ok, edgefall(ach, key))
        Cr = np.zeros(len(BANDS))
        E = np.clip(E, -18, 18); C = np.clip(C, -18, 18)
        tabs[key] = {'F': F.tolist(), 'edgeDb': E.tolist(), 'centreDb': C.tolist(), 'edgeRing': Er.tolist(),
                     'centreRing': Cr.tolist(), 'target': Rt.tolist(), 'fallRec': fall_rec.tolist(), 'fallOk': ok.tolist(),
                     'recVel': vh.tolist()}
    os.makedirs(outd, exist_ok=True)
    json.dump(tabs, open(os.path.join(outd, 'tables.json'), 'w'), indent=1)
    fm = lambda a: '{ ' + ', '.join('%.3f' % v for v in a) + ' }'
    lines = ['// The drums\' strike position by frequency (StrikeShape.h; Kris, 2026-12-29). Generated by',
             '// tools/fit/strike/edge_cal.py from the recording\'s measure (tools/fit/strike/rec.json): do not edit by hand.',
             '#pragma once', '#include "StrikeShape.h"', '#include <cstring>', '', 'namespace tympanis', '{',
             'inline const StrikeShape kStrikeShapes[] = {']
    for key, _, _ in MODELS:
        T = tabs[key]
        lines.append('    { "%s",' % key)
        lines.append('      { ' + ', '.join(fm(r) for r in T['edgeDb']) + ' },')
        lines.append('      { ' + ', '.join(fm(r) for r in T['centreDb']) + ' },')
        lines.append('      ' + fm(T['edgeRing']) + ',')
        lines.append('      ' + fm(T['centreRing']) + ' },')
    lines += ['};', 'inline const StrikeShape* strikeShapeOf(const char* key)', '{',
              '    for (const auto& s : kStrikeShapes)', '        if (std::strcmp(s.key, key) == 0) return &s;',
              '    return nullptr;', '}', '}', '']
    open(os.path.join(outd, 'StrikeShapes.h'), 'w').write('\n'.join(lines))


def cmd_report(recp, ourp, tabp=None):
    rec = json.load(open(recp)); o = json.load(open(ourp)); tab = json.load(open(tabp)) if tabp else None
    np.set_printoptions(precision=1, suppress=True, linewidth=170)
    for key, t, w in SET:
        fit, lfit, (fall_rec, ok), vh = rec_fit(rec, o[key], w)
        got = change(o, key, '0.95', '0.00', 'body'); gl = [o[key][str(v)]['0.95']['level'] - o[key][str(v)]['0.00']['level'] for v in VELS]
        err = got - (np.array(tab[key]['target']) if tab else fit)
        R = rec[str(w if w is not None else 0)][2:]
        wr = np.array([[h[p]['width'][i] for i in range(3)] for h in R for p in ('centre', 'edge')]).reshape(len(R), 2, 3).mean(0)
        wo = np.array([[o[key][str(v)][p]['width'][i] for i in range(3)] for v in VELS[2:] for p in ('0.00', '0.95')]).reshape(4, 2, 3).mean(0)
        pk = [o[key][str(v)]['0.95'].get('peak', 0) - o[key][str(v)]['0.00'].get('peak', 0) for v in VELS]
        print('%-12s level %s dB; band error rms %.1f max %.1f; edge peak - centre peak %s' % (key, np.array(gl), np.sqrt(np.mean(err ** 2)), np.abs(err).max(), np.array(pk)))
        print('             edge fall body->tail: got %s\n                                   rec %s (used %s)' % (edgefall(o, key), fall_rec, ok.astype(int)))
        print('             width body/tail/late centre %s edge %s | rec centre %s edge %s' % (wo[0], wo[1], wr[0], wr[1]))


if __name__ == '__main__':
    c = sys.argv[1]
    if c == 'rec': cmd_rec(sys.argv[2], sys.argv[3])
    elif c == 'ours': cmd_ours(sys.argv[2], sys.argv[3])
    elif c == 'tables': cmd_tables(*sys.argv[2:])
    elif c == 'report': cmd_report(*sys.argv[2:])
    else: raise SystemExit(__doc__)
