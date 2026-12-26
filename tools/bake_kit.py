#!/usr/bin/env python3
"""Bake the kit's modal models into the data the C++ engine reads (resources/bake/*.bake.json).

The C++ engine has no Bessel functions and no numpy random generator, so everything that
the Python engine (prototype/engine.py) derives from those is computed here, once:

  - the strike-position gain per slot on a radius grid (head and rim articulations, not kicks)
  - the squared mode shape per slot on the same grid (re-strike damping)
  - the uneven-lug-tension tables (which slots get a twin, split size, eigen-angle, strike angle)
  - the noise-band level corrections (the Python engine measures each band filter's gain on a
    fixed noise sequence; the ratio to the exact filter gain is baked so the C++ engine keeps
    the same band levels at any sample rate)
  - the sympathetic snare-head bank (snares)

The model data itself (layers, noise, modelled transients) is copied unchanged.

Usage: python3 tools/bake_kit.py            (writes resources/bake/)
       python3 tools/bake_kit.py --check    (fails if the committed bake differs)
"""
import argparse, json, os, shutil, sys
import numpy as np
from scipy.signal import butter, sosfilt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'prototype'))
import engine as E  # noqa: E402

# Kit order: this is the drum index order used by the C++ kit (and the snare-buzz order).
# Snare 1 and Snare 2 are the Snare's wires-on and wires-off models, Snare 4 and snare4_off the
# Popcorn Snare's (Kris, 2026-11-26; plugin/KitMap.h). Snare 1 and 2 keep their places (2 and 3),
# and the toms theirs, so they play the same bits as before Snare 3 left the kit. Snare 3 and
# snare3_off, the piccolo's wires-on and wires-off models (the Snare's PICCOLO size, Kris
# 2026-11-28), come last, so every other drum keeps its index and its place in the snare buzz.
KIT = [
    # the bass drums, the Snare (wires on, snare1, and off, snare2) and the gong drum refitted (Kris, 2026-12-22) to his own
    # stereo ladder recordings, the way the toms were; stereo drums (docs/ENGINE.md, "Stereo drums"). The Snare's head,
    # rim shot and cross stick each in their own block of slots. The SP models they replace (KICK_705, KICK_707,
    # SNRE_720, SNRE_722, TOM_735_SPgongtom1) are kept unbaked: tools/snares_off.py still derives from SNRE_720 / 722
    # Kick 1 and Kick 2: main's ddrum SP kicks in faux stereo (Kris, 2026-12-24; tools/fit/kicks/faux_kicks.py)
    ('kick1',   'KICK_705_SPkick2_DRY7S'),
    ('kick2',   'KICK_707_SPkick2_DRY7S'),
    # since 2026-12-25 on one bank of tones (tools/fit/main_snare_shared/share_bank.py: SNRE_990_Main_on and
    # SNRE_991_Main_off, each its own values, slot k one mode in both)
    ('snare1',  'SNRE_993_Main_on_shared'),
    ('snare2',  'SNRE_994_Main_off_shared'),
    ('snare4',  'SNRE_725_SPsnare4_shared'),
    ('snare4_off', 'SNRE_725_SPsnare4_off_derived'),   # tools/snares_off.py
    # the redone toms (Kris, 2026-12-20): fitted to his own stereo head recordings, stereo drums with one image
    # per mode (docs/ENGINE.md, "Stereo drums"); they replace the SP toms (TOM_729 .. TOM_734, kept unbaked)
    ('tom1',    'TOM_970_Tom10in'),
    ('tom2',    'TOM_971_Tom12in'),
    ('tom3',    'TOM_972_Tom13in'),
    ('tom4',    'TOM_973_Tom14in'),
    ('tom5',    'TOM_975_Floor16in'),
    ('tom6',    'TOM_976_Floor18in'),
    ('gong',    'TOM_735_Gong22_stereo'),
    ('octo1',   'TOM_736_SPoctoban1_DRY7S'),
    ('octo2',   'TOM_737_SPoctoban2_DRY7S'),
    ('octo3',   'TOM_738_SPoctoban3_DRY7S'),
    ('octo4',   'TOM_739_SPoctoban4_DRY7S'),
    ('snare3',  'SNRE_724_SPsnare3_shared'),
    ('snare3_off', 'SNRE_724_SPsnare3_off_derived'),   # tools/snares_off.py
    # the roto-toms (Kris, 2026-12-11): fitted to the ddrum library's Roto 8", 10" and 12" toms, their
    # rim shots modelled (docs/ENGINE.md, "The roto-toms"); last, so every other drum keeps its index
    ('roto8',   'TOM_950_Roto_8tom'),
    ('roto10',  'TOM_951_Roto_10tom'),
    ('roto12',  'TOM_952_Roto_12tom'),
    # the copper snare 14" x 7" (Kris, 2026-12-12): fitted to recordings of the drum at its medium tuning, wires on
    # and off (docs/ENGINE.md, "The copper snare"). Last, so every other drum keeps its index
    ('snarecu',     'SNRE_960_Copper14x7'),
    ('snarecu_off', 'SNRE_960_Copper14x7_off'),
    # the new 15" rack tom (Kris, 2026-12-20: 15 x 14, 8 lugs), with the redone toms. Last, so every other drum
    # keeps its index
    ('tom15',   'TOM_974_Tom15in'),
    # the refit stereo kicks, 24" x 16" drums (Kris, 2026-12-24): kit-builder types Kick 3 and Kick 4, last so every
    # other drum keeps its index
    ('kick3',   'KICK_980_Kick1'),
    ('kick4',   'KICK_981_Kick2'),
]
# The kit's catalog head diameters where they differ from the prototype's NATIVE_IN, which gives
# every snare 14" (Kris, 2026-11-24: Snare 4 is a 10" snare). native_in is only the Size
# parameter's reference: at the catalog size the drum sounds as modelled (sf = 1); its range is
# 0.5x .. 2x that. Nothing else in the bake depends on it.
CATALOG_IN = {'snare4': 10.0, 'snare4_off': 10.0, 'roto8': 8.0, 'roto10': 10.0, 'roto12': 12.0, 'kick3': 24.0, 'kick4': 24.0}
# Baked and checked like the kit's drums, but not in the kit (not in kit.bake.json, not packed into
# the plugin). None now: Snare 3, kept here from 2026-11-26, is back as the piccolo.
RESERVED = []
# The Snare's Wire Tension target (Kris, 2026-12-22, sweep S32): the wires-off recordings fitted onto the wires-on model's
# slots (tools/fit/new_drums/onto_on.py), baked into the wires-on drum's file as "wire_target" (KitData.cpp: DrumData::
# wireTarget); not a drum of its own
WIRE_TARGET = {'snare1': 'SNRE_995_Main_wire_target_shared'}
# Its long rings capped at the wires-off drum's (Kris, 2026-12-23, Wire Tension V3; tools/fit/new_drums/target_cap.py): the
# head goes all the way to the target as the wires loosen, and its 1069 Hz rang 1.9 s, a bell. The model file stays as it is.
WIRE_TARGET_CAP = {'snare1': 'SNRE_994_Main_off_shared'}
# Snares with no sympathetic head bank and wire buzz: the Popcorn Snare's wires-off model only
# plays when hit, so the kit's buzz stays as it was (Kris, 2026-11-26).
NO_SYM = {'snare4_off'}
# Lugs per head where the plugin's drums differ from the prototype's assumed counts (LUGS in the
# locked prototype/engine.py: 10 on the gong drum and every snare): the gong drum 8 (Kris,
# 2026-12-02 / 2026-12-06) and every snare model 8, as drawn (the Snare, its wires-off model and
# the piccolo since 2026-11-28; the Popcorn Snare as drawn from the start). Lug Detune's split
# pattern follows (each head's random tension per lug, from the same seed); at Lug Detune 0
# nothing changes. Applied to the prototype's class here, so the port check (tools/ref_check.py,
# which imports this module) uses the same counts.
# The roto-toms: their tuning rods, as drawn (5 on the 8", 6 on the 10" and 12"), not in the prototype's
# table (its default, 8, before).
LUG_COUNTS = {'TOM_735': 8, 'SNRE': 8}
ROTO_LUGS = {'TOM_950': 5, 'TOM_951': 6, 'TOM_952': 6}
# The copper snare: 10 lugs, as drawn (first, so its models don't take the other snares' 8)
COPPER_LUGS = {'SNRE_960': 10}
E.ModalDrum.LUGS = {**COPPER_LUGS, **{k: LUG_COUNTS.get(k, v) for k, v in E.ModalDrum.LUGS.items()}, **ROTO_LUGS}
GRID_STEP = 0.01          # radius grid r = i / 100, i = 0 .. 95 (0 = centre, 0.95 = max strike_pos)
GRID_N = 96
SR = E.SR


def exact_norm(sos):
    """1 / RMS gain of the filter for unit white noise: 1 / sqrt(sum h^2)."""
    x = np.zeros(1 << 17); x[0] = 1.0
    h = sosfilt(sos, x)
    return 1.0 / np.sqrt(np.sum(h * h))


def shape2_fast(d, r, cache):
    """prototype/engine.py ModalDrum._shape2(r), with the per-mode rim normalisers computed once."""
    from scipy.special import jn
    if 'tab' not in cache:
        rr = np.linspace(0, 1, 200)
        cache['tab'] = np.array([np.max(jn(m_, j_ * rr) ** 2) for m_, j_ in zip(d._tab_m, d._tab_j)])
        cache['lo'] = {k: np.max(jn(d.mode_m[k], d.mode_j[k] * rr) ** 2) for k in np.where(d.mode_kind == 1)[0]}
    w = np.ones(len(d.mode_kind))
    mm = d.mode_kind == 0; w[mm] = jn(0, 2.4048 * r) ** 2
    for k in np.where(d.mode_kind == 1)[0]:
        w[k] = jn(d.mode_m[k], d.mode_j[k] * r) ** 2 / cache['lo'][k]
    vals = jn(d._tab_m, d._tab_j * r) ** 2 / cache['tab']
    for k in np.where(d.mode_kind == 2)[0]:
        ix = d.dense_idx[k]
        if ix is None or len(ix) == 0: w[k] = 0.3; continue
        w[k] = np.mean(vals[ix])
    return np.clip(w, 0, 1)


def fl(a):
    return [float(v) for v in np.asarray(a, dtype=float).ravel()]


def layer_out(l):
    tr = l.get('transient') or {}
    return {
        'freq': fl(l['freq']), 'decay': fl(l['decay']), 'amp': fl(l['amp']), 'phase': fl(l['phase']),
        'glide_g': float(l['glide_g']), 'glide_tau': float(l['glide_tau']),
        'glide_g2': float(l.get('glide_g2', 0.0)), 'glide_tau2': float(l.get('glide_tau2', 1.0)),
        'glide_w': fl(l['glide_w']) if 'glide_w' in l else None,
        'noise_peak': [float(b['peak_rms']) for b in l['noise']],
        'noise_decay': [float(b['decay']) for b in l['noise']],
        'tr_modes': [fl(r) for r in tr.get('modes', [])],          # rows: f, d, a, phase
        'tr_pulses': [fl(r) for r in tr.get('pulses', [])],        # rows: t0, fpeak, amp
        'tr_burst': [fl(r) for r in tr.get('burst', [])],          # rows per burst band: peak, t_peak, decay
    }


def stereo_layers(L, u):
    """A stereo model's layers as one channel hears them: each slot's amplitude and phase times that channel's
    fixed weight u (prototype/engine.py's stereo drums: the channel is Re(u z) of the one bank)"""
    out = []
    for l in L:
        ph = np.asarray(l['phase']); z = np.asarray(l['amp']) * np.exp(1j * ph) * u
        # a slot silent in this layer keeps its phase (in the channel's basis): the edge tones play from it
        phase = np.where(np.abs(z) > 0, np.angle(z), np.angle(np.exp(1j * ph) * np.where(np.asarray(u) == 0, 1, u)))
        out.append({**l, 'amp': np.abs(z).tolist(), 'phase': phase.tolist()})
    return out


def bank_basis(uL, uR):
    """A stereo drum's one mode bank in C++ (Engine.cpp, "one bank, two outputs"): each slot's state is kept as its
    louder channel hears it (u_dom = uL or uR, whichever is larger), so that channel reads the state as it is and
    the other through c = u_other / u_dom (|c| <= 1). Returns u_dom and, per slot, [cL re, cL im, cR re, cR im]
    with the louder channel's weight exactly 1."""
    uL = np.asarray(uL); uR = np.asarray(uR)
    domL = np.abs(uL) >= np.abs(uR)
    udom = np.where(domL, uL, uR)
    out = []
    for k in range(len(uL)):
        c = 0j if udom[k] == 0 else (uR[k] / udom[k] if domL[k] else uL[k] / udom[k])
        out.append([1.0, 0.0, float(c.real), float(c.imag)] if domL[k] else [float(c.real), float(c.imag), 1.0, 0.0])
    return udom, out


def right_layer(l):
    """the R channel's per-layer data (KitData.cpp's "right"): its amplitudes, phases, noise layer, transient"""
    o = layer_out({**l, 'noise': l['noise_r'], 'transient': l.get('transient_r')})
    return {k: o[k] for k in ('amp', 'phase', 'noise_peak', 'noise_decay', 'tr_modes', 'tr_pulses', 'tr_burst')}


# The drums whose stereo image is held steady across velocity at the bake (tools/steady_image.py; Kris, 2026-12-24):
# the 10" tom (Tom 1), which the 8" plays too. The locked model file is read as it is.
STEADY_IMAGE = {'tom1'}
_steady_files = {}


def model_file(key, model):
    """The model file a drum is baked (and port-checked) from: its own, or for STEADY_IMAGE a steadied copy under the
    same file name (the engine's per-model seeds go by the name)"""
    path = os.path.join(ROOT, 'resources', 'models', model + '.json')
    if key not in STEADY_IMAGE: return path
    if key not in _steady_files:
        import tempfile
        from steady_image import steady
        out = os.path.join(tempfile.mkdtemp(), model + '.json')
        json.dump(steady(json.load(open(path))), open(out, 'w'))
        _steady_files[key] = out
    return _steady_files[key]


def bake_drum(key, model, path=None):
    path = path or model_file(key, model)
    # a model that names a seed model (the main Snare's shared-bank models: their source models'): the prototype reads it
    # under that name, so everything it draws from the name (the old Lug Detune's tension pattern) is the source's, and
    # the engine seeds its noise and hit variation from it (DrumData::seedModel)
    seed = json.load(open(path)).get('seed_model')
    if seed:
        import tempfile
        sdir = tempfile.mkdtemp(); spath = os.path.join(sdir, seed + '.json')
        shutil.copyfile(path, spath); path = spath
    d = E.ModalDrum(path, restrike_damp=True, variation=False)
    m = d.m
    arts = m.get('articulations') or {'head': {'layers': m['layers']}}
    for a, v in arts.items():
        if float(v.get('click_gain', 0.0) or 0.0) != 0.0:
            raise SystemExit(f'{model}: {a} click_gain != 0 is not supported by the C++ engine')
    K = len(d.mode_kind)

    # strike-position gain grids, per articulation that uses one (head and rim; never side sticks):
    # _strike_gain uses the articulation's own amplitudes and decays. The bass drums too, for the
    # plugin's Beater Height (Kris, 2026-11-29): the prototype keeps their beater where it was
    # sampled (_strike_gain returns 1), so their grid is _strike_gain's as for the other drums, the
    # kick flag lifted while it is made; at r0 it is 1 (the prototype's and the port check's strike).
    def strike_grids(dd, KK):
        out = {}
        kick = dd.is_kick
        dd.is_kick = False
        for art in arts:
            if art == 'side': continue
            dd._use_art(art)
            rows = []
            for i in range(GRID_N):
                dd.strike_pos = i / 100
                g = dd._strike_gain()
                rows.append(fl(np.broadcast_to(np.asarray(g, float), (KK,))))
            out[art] = rows
        dd.is_kick = kick
        dd.strike_pos = dd.r0
        dd._use_art('head')
        return out
    gain_grid = strike_grids(d, K)
    if seed:
        # a shared-bank model (the main Snare's, 2026-12-25): its own tones' strike gains as its source model gives them,
        # so a hit off r0 (Hit Variation, Strike Position) plays as on the source to the last bit: _strike_gain's energy
        # sums run over the slot list, and the shared list's extra slots (silent in this model) change their rounding
        # (1-3 ulp; one sample in 96000 off by 1 float ulp, Snare head at velocity 100). Each source slot is found by its
        # values (every articulation's layers alike); the extra slots keep the shared model's own strike gains.
        src = json.load(open(model_file(key, seed)))
        sarts = src.get('articulations') or {'head': {'layers': src['layers']}}
        def slot_key(aa, k):
            return tuple((a, li, L['freq'][k], L['decay'][k], L['amp'][k], L['phase'][k])
                         for a in sorted(aa) for li, L in enumerate(aa[a]['layers']))
        own = {}
        for k in range(K): own.setdefault(slot_key(arts, k), []).append(k)
        K0 = len(sarts['head']['layers'][0]['freq'])
        where = [own.get(slot_key(sarts, k), [None]) for k in range(K0)]
        if sorted(sarts) == sorted(arts) and all(len(w) == 1 and w[0] is not None for w in where):
            ds = E.ModalDrum(model_file(key, seed), restrike_damp=True, variation=False)
            src_grid = strike_grids(ds, K0)
            for art in gain_grid:
                for i in range(GRID_N):
                    row = list(gain_grid[art][i])
                    for k0, (k,) in enumerate(where): row[k] = src_grid[art][i][k0]
                    gain_grid[art][i] = row
        # else (the wire target, SNRE_995: its seed SNRE_992 was refitted onto the shared tones, not copied): its own grids
    cache = {}
    shape_grid = [fl(shape2_fast(d, i / 100, cache)) for i in range(GRID_N)]
    for r in (0.05, 0.35, 0.55, 0.9):        # the radii the engine actually uses: must equal the prototype's
        ref = d._shape2(r); got = shape2_fast(d, r, cache)
        if np.max(np.abs(ref - got)) > 1e-12: raise SystemExit(f'{model}: shape2 mismatch at r={r}')

    corr = [float(d.bnorm[j] / exact_norm(s)) for j, s in enumerate(d.sos)]

    out = {
        'key': key, 'model': model, 'K': K, **({'seed_model': seed} if seed else {}),
        'kind': 'kick' if d.is_kick else ('snare' if model.startswith('SNRE') else ('octoban' if d.is_octoban else 'tom')),
        'native_in': float(CATALOG_IN.get(key, d.D0)), 'f_main': float(d.f_main), 'fref': float(d.fref), 'r0': float(d.r0),
        'glide_gmax': float(d.gmax),
        'bands': [[float(lo), float(hi)] for lo, hi in d.bands],
        'band_norm_corr': corr,
        # a stereo drum's layers in its bank's basis (bank_basis: each slot as its louder channel hears it)
        'articulations': {a: [layer_out(l) for l in (stereo_layers(v['layers'], bank_basis(d.uL, d.uR)[0]) if d.stereo else v['layers'])]
                          for a, v in arts.items()},
        'lug': {
            'count': int(next((v for k, v in d.LUGS.items() if model.startswith(k)), 8)),
            'slots': [int(s) for s in d.lugS],
            'rel': fl(d.lug_rel[d.lugS]), 'phi': fl(d.lug_phi[d.lugS]), 'm': [int(v) for v in d.lug_m[d.lugS]],
            'theta': float(d.lug_theta), 'sigma': float(d.LUG_SIGMA),
        },
        'tube_cluster': [int(v) for v in (np.abs(np.log(d.LF[d.nl // 2] / d.f_main)) < np.log(1.10))] if d.is_octoban else None,
        'grid_step': GRID_STEP,
        'strike_gain_grid': gain_grid,
        'shape2_grid': shape_grid,
    }
    if m.get('edge'):
        # strike position's edge tones (prototype/engine.py EDGE_DEAD; Kris, 2026-12-21): per head layer, each slot's
        # edge amplitude in the bank's basis (as the layers above), and the low modes' shorter ring
        ud = np.abs(bank_basis(d.uL, d.uR)[0]) if d.stereo else np.ones(K)
        for i, lo in enumerate(out['articulations']['head']):
            lo['edge'] = fl(np.asarray(m['edge']['amp'][i], float) * ud)
        out['edge_alpha'] = float(m['edge'].get('alpha', 0.0))
        if float(m['edge'].get('rim_db', 0.0)) != 0.0:
            out['edge_rim_db'] = float(m['edge']['rim_db'])   # the hit quieter toward the rim (the gong drum, 2026-12-22)
    if d.m.get('levels_kept'):
        # a model whose layers carry its recorded level steps (the redone toms' levels.py, matched to the engine's
        # 30 dB velocity range): it plays at that range, whatever the kit's (Kris, 2026-12-21; KitData velRangeDb)
        out['vel_range_db'] = 30.0
    if d.stereo:
        # a stereo drum (the redone toms): one mode bank (the layers above, in its basis) heard in L and R through
        # "bank_out"; "right" holds the R channel's own noise layer and transient, and its amplitudes as R hears
        # them (for the R channel's per-hit calculations: CALFTONE's energies, the driven contact's one-shot); the
        # derived tables above (grids, lug twins, f_main) come from the shared bank and serve both
        out['bank_out'] = bank_basis(d.uL, d.uR)[1]
        # each slot's |u_dom|: the layers above are the shared amplitude times it, and the engine blends two layers'
        # amplitudes in the shared amplitude's own scale (the prototype's log blend, its 1e-9 floor included)
        out['bank_scale'] = fl(np.abs(bank_basis(d.uL, d.uR)[0]))
        out['right'] = {
            'bands': [[float(lo), float(hi)] for lo, hi in d.bandsR],
            'band_norm_corr': [float(d.bnormR[j] / exact_norm(s_)) for j, s_ in enumerate(d.sosR)],
            'articulations': {a: [right_layer(l) for l in stereo_layers(v['layers'], d.uR)] for a, v in arts.items()},
        }
    if out['kind'] == 'snare' and key not in NO_SYM:
        k = E.Kit({key: d}, snare_buzz=0.5)
        S = k.sym[key]
        out['sym'] = {'freq': fl(S['F']), 'decay': fl(S['D']), 'w': fl(S['w']), 'href': float(S['href']),
                      'noise_peak': fl(S['nb'])}
    return out


def burst_corr():
    sos = [butter(2, [lo, min(hi, 20000)], 'band', fs=SR, output='sos') for lo, hi in E.BURST_BANDS]
    rb = np.random.default_rng(0).standard_normal(1 << 16)
    py = [1 / np.sqrt(np.mean(sosfilt(s, rb)[2000:] ** 2)) for s in sos]
    return [float(p / exact_norm(s)) for p, s in zip(py, sos)]


def same(a, b, tol=1e-9):
    """Equal up to float rounding (numpy/scipy versions may differ in the last digits)."""
    if isinstance(a, dict):
        return isinstance(b, dict) and a.keys() == b.keys() and all(same(a[k], b[k], tol) for k in a)
    if isinstance(a, list):
        return isinstance(b, list) and len(a) == len(b) and all(same(x, y, tol) for x, y in zip(a, b))
    if isinstance(a, float) or isinstance(b, float):
        return abs(a - b) <= tol * max(1.0, abs(a), abs(b))
    return a == b


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--out', default=os.path.join(ROOT, 'resources', 'bake'))
    a = ap.parse_args()
    files = {}
    files['kit.bake.json'] = {
        'sample_rate_baked': SR, 'block': E.BLK,
        'drums': [k for k, _ in KIT],
        'burst_bands': [[float(lo), float(hi)] for lo, hi in E.BURST_BANDS],
        'burst_norm_corr': burst_corr(),
    }
    for key, model in KIT + RESERVED:
        files[f'{key}.bake.json'] = bake_drum(key, model)
        if key in WIRE_TARGET:
            tpath = None
            if key in WIRE_TARGET_CAP:
                # the capped target, written under its own file name (the engine's per-model seeds go by the name)
                import tempfile
                sys.path.insert(0, os.path.join(ROOT, 'tools', 'fit', 'new_drums')); import target_cap  # noqa: E402
                rd = lambda m: json.load(open(os.path.join(ROOT, 'resources', 'models', m + '.json')))
                tdir = tempfile.mkdtemp(); tpath = os.path.join(tdir, WIRE_TARGET[key] + '.json')
                json.dump(target_cap.fix_rim_top(target_cap.cap_target(rd(WIRE_TARGET[key]), rd(WIRE_TARGET_CAP[key]))), open(tpath, 'w'))
            files[f'{key}.bake.json']['wire_target'] = bake_drum(key, WIRE_TARGET[key], tpath)
    bad = []
    os.makedirs(a.out, exist_ok=True)
    for name, obj in files.items():
        text = json.dumps(obj, separators=(',', ':')) + '\n'
        p = os.path.join(a.out, name)
        if a.check:
            if not os.path.exists(p) or not same(json.load(open(p)), json.loads(text)):
                bad.append(name)
        else:
            open(p, 'w').write(text)
            print(f'{name}: {len(text) / 1e6:.2f} MB')
    if bad:
        print('bake differs from resources/bake/:', ', '.join(bad)); sys.exit(1)


if __name__ == '__main__':
    main()
