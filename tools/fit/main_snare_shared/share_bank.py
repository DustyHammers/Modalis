"""The main Snare on one bank of tones (Kris, 2026-12-25): its wires-on and wires-off models, fitted separately
(SNRE_990_Main_on, SNRE_991_Main_off), put on one slot list so slot k is the same mode in both, as the copper's, the
piccolo's and the Popcorn Snare's are. Nothing is refitted: each model keeps its own values for its own slots exactly
(frequency, decay, level, phase, glide weight, stereo image and edge tone per articulation and layer), so both
defaults sound as before. A slot the other model has and this one has not is silent in this one (level 0; its
frequency, decay and image the other model's, so the bank is sane).

Matching: each slot's frequency is its median over the articulations and layers where it sounds (else its head
layer 0's). The wires-on model's slots, loudest first, each take the nearest wires-off slot within TOL cents not yet
taken (the mode families lie further apart than that); the rest stay one model's own. Every slot of both is kept,
the silent ones too. The union keeps the wires-on model's slots in their own order, the wires-off model's own after.

The Wire Tension target (SNRE_992_Main_wire_target, on the wires-on model's slots) goes onto the union by the wires-on
model's map. Each model names its source as "seed_model": what the engine and the bake draw from a model's name (its
noise, its hit variation, the old Lug Detune's pattern) stays the source's, so the plugin plays them bit for bit.

Usage: share_bank.py MODELS_DIR OUT_DIR  (writes SNRE_993_Main_on_shared, SNRE_994_Main_off_shared,
SNRE_995_Main_wire_target_shared and share_map.json)"""
import copy, json, os, sys
import numpy as np

TOL = 50.0   # cents
ON, OFF, TARGET = 'SNRE_990_Main_on', 'SNRE_991_Main_off', 'SNRE_992_Main_wire_target'
OUT_ON, OUT_OFF, OUT_TARGET = 'SNRE_993_Main_on_shared', 'SNRE_994_Main_off_shared', 'SNRE_995_Main_wire_target_shared'
PER_SLOT = ('freq', 'decay', 'amp', 'phase', 'glide_w')


def slot_freqs(m):
    """each slot's frequency (median where it sounds, else head layer 0's) and its largest energy (amp^2 / decay)"""
    K = m['K']
    fs = [[] for _ in range(K)]
    E = np.zeros(K)
    for A in m['articulations'].values():
        for l in A['layers']:
            f, a, d = np.asarray(l['freq']), np.abs(np.asarray(l['amp'])), np.asarray(l['decay'])
            for k in np.flatnonzero(a > 0):
                fs[k].append(f[k])
                E[k] = max(E[k], a[k] ** 2 / max(d[k], 1e-3))
    f0 = np.asarray(m['articulations']['head']['layers'][0]['freq'])
    return np.array([np.median(x) if x else f0[k] for k, x in enumerate(fs)]), E


def match(fo, Eo, ff):
    """wires-on slot -> wires-off slot (or -1): loudest wires-on first, nearest free wires-off slot within TOL"""
    pair = -np.ones(len(fo), int)
    used = np.zeros(len(ff), bool)
    for k in sorted(range(len(fo)), key=lambda k: -Eo[k]):
        dc = np.abs(1200 * np.log2(ff / fo[k]))
        dc[used] = np.inf
        j = int(np.argmin(dc))
        if dc[j] <= TOL:
            pair[k] = j
            used[j] = True
    return pair


def remap(m, src, partner, psrc, name, note):
    """model m on the union: src[s] its own slot for union slot s (or -1), psrc[s] the partner's; partner fills gaps"""
    out = copy.deepcopy(m)
    U = len(src)

    def layer(l, pl):
        for key in PER_SLOT:
            mine, theirs = l[key], pl[key]
            l[key] = [mine[src[s]] if src[s] >= 0 else (0.0 if key in ('amp', 'phase') else theirs[psrc[s]]) for s in range(U)]

    for a, A in out['articulations'].items():
        for i, l in enumerate(A['layers']):
            layer(l, partner['articulations'][a]['layers'][i])
    if 'layers' in out:
        for i, l in enumerate(out['layers']):
            layer(l, partner['layers'][i])
    for side in ('uL', 'uR'):
        mine, theirs = m['stereo'][side], partner['stereo'][side]
        out['stereo'][side] = [mine[src[s]] if src[s] >= 0 else theirs[psrc[s]] for s in range(U)]
    if 'edge' in out:
        out['edge']['amp'] = [[row[src[s]] if src[s] >= 0 else 0.0 for s in range(U)] for row in m['edge']['amp']]
    out['K'] = U
    out['seed_model'] = m['drum']   # what the engine and the bake draw from a model's name stays the source's
    out['drum'] = name
    out['fix'] = (m.get('fix', '') + ' ' + note).strip()
    return out


def main(mdir, odir):
    rd = lambda n: json.load(open(os.path.join(mdir, n + '.json')))
    on, off, tg = rd(ON), rd(OFF), rd(TARGET)
    assert on['K'] == tg['K'], 'the target is on the wires-on model\'s slots'
    fo, Eo = slot_freqs(on)
    ff, _ = slot_freqs(off)
    pair = match(fo, Eo, ff)
    # the union: the wires-on model's slots in their own order (each with its match, if any), then the wires-off model's
    # own in theirs; so the wires-on model and its target keep every table the bake and engine build in slot order (the
    # snare buzz's modes, its reference level), bit for bit
    slots = [(k, int(pair[k]), fo[k]) for k in range(len(fo))]
    taken = set(int(j) for j in pair if j >= 0)
    slots += [(-1, j, ff[j]) for j in range(len(ff)) if j not in taken]
    son = [t[0] for t in slots]
    soff = [t[1] for t in slots]
    note = (f'Shared bank (Kris, 2026-12-25; tools/fit/main_snare_shared/share_bank.py): {ON} and {OFF} on one slot '
            f'list of {len(slots)} ({int((pair >= 0).sum())} modes matched within {TOL:.0f} cents), each its own values.')
    # gaps filled from the partner: for a wires-on-only slot the wires-off model takes the wires-on values, and back
    out_on = remap(on, son, off, soff, OUT_ON, note)
    out_off = remap(off, soff, on, son, OUT_OFF, note)
    out_tg = remap(tg, son, off, soff, OUT_TARGET, note + f' The Wire Tension target {TARGET} by the wires-on map.')
    os.makedirs(odir, exist_ok=True)
    for mm in (out_on, out_off, out_tg):
        json.dump(mm, open(os.path.join(odir, mm['drum'] + '.json'), 'w'))
    json.dump({'tol_cents': TOL, 'on': son, 'off': soff,
               'freq': [round(float(t[2]), 3) for t in slots]}, open(os.path.join(odir, 'share_map.json'), 'w'))
    print(f'{len(slots)} slots: {int((pair >= 0).sum())} matched, {sum(1 for k in son if k >= 0) - int((pair >= 0).sum())} '
          f'wires-on only, {sum(1 for j in soff if j >= 0) - int((pair >= 0).sum())} wires-off only')


if __name__ == '__main__':
    main(*sys.argv[1:3])
