"""Copper snare v2: the articulations with no recording, derived from snare data only (no roto-tom rules).

1. Rim shot velocities. Each tuning has one recorded rim shot, the hardest. Snare 1 (SNRE_720, locked, read
   only) has five recorded rim shot layers; per 1/3 octave its change from the hardest layer to each softer
   one (level of its modes, their energy-weighted decay rate, its noise bands' level and decay, its contact)
   is applied to this drum's rim shot at the same relative velocity.
2. Cross stick (side). Snare 1's fitted cross stick against its rim shot at the same velocity: per 1/3 octave
   level and decay change, applied to this drum's rim shot layer (tools/derive_arts.py's rule); Snare 1's
   cross-stick contact. Noise T60 at most 1 s, as every snare model.
Usage: derive_arts2.py <shared model>   (in place)"""
import sys, json, copy, math, numpy as np
sys.path.insert(0, '/home/claude/work/copper/pipe/tools'); sys.path.insert(0, '/home/claude/work/kit79/prototype')
import derive_arts as DA
S1 = DA.S1; EDG = DA.EDG; bidx = DA.bidx

def fill(x):
    ok = np.isfinite(x)
    return np.interp(np.arange(len(x)), np.where(ok)[0], x[ok]) if ok.any() else np.zeros(len(x))

def change(La, Lb):
    """per 1/3 octave: log level ratio and log decay ratio of modes, b against a"""
    ea, da = DA.band_stats(La); eb, db = DA.band_stats(Lb)
    lv = np.where((ea > 0) & (eb > 0), 0.5 * np.log(np.maximum(eb, 1e-30) / np.maximum(ea, 1e-30)), np.nan)
    return np.clip(fill(lv), math.log(10 ** (-40 / 20)), math.log(10 ** (6 / 20))), np.clip(fill(db - da), math.log(0.5), math.log(2))

def noise_match(nb_target, La, Lb, lvl_clip=(0.01, 3), dec_clip=(0.5, 2)):
    for b in nb_target:
        a_ = [x for x in La['noise'] if abs(math.log(x['lo'] / b['lo'])) < 0.05]; b_ = [x for x in Lb['noise'] if abs(math.log(x['lo'] / b['lo'])) < 0.05]
        if a_ and b_:
            b['peak_rms'] = float(b['peak_rms'] * np.clip(b_[0]['peak_rms'] / max(a_[0]['peak_rms'], 1e-12), *lvl_clip))
            b['decay'] = float(max(b['decay'] * np.clip(b_[0]['decay'] / a_[0]['decay'], *dec_clip), 6.91))

def rim_layers(m):
    R0 = m['articulations']['rim']['layers'][0]; nh = len(m['articulations']['head']['layers'])
    Sr = S1['articulations']['rim']['layers']; out = []
    for i in range(nh):
        t = i / (nh - 1); s0, si = Sr[0], DA.pick(Sr, t)
        lv, dd = change(s0, si)
        L = copy.deepcopy(R0); L['v'] = i + 1
        F, D, A = (np.array(L[k], float) for k in ('freq', 'decay', 'amp'))
        for k in range(len(F)):
            if A[k] > 0: b = bidx(F[k]); A[k] *= math.exp(lv[b]); D[k] *= math.exp(dd[b])
        L['amp'], L['decay'] = A.tolist(), D.tolist()
        noise_match(L['noise'], s0, si)
        tr = L['transient']; t0, ti = s0['transient'], si['transient']
        # contact: modes and burst follow the band levels; pulses follow Snare 1's pulses (total amplitude, sharpness)
        tr['modes'] = [[f, d, a * math.exp(lv[bidx(f)]), p] for f, d, a, p in tr['modes']]
        import engine
        tr['burst'] = [[pk * math.exp(lv[bidx(math.sqrt(lo * hi))]), tp, d] for (pk, tp, d), (lo, hi) in zip(tr['burst'], engine.BURST_BANDS)]
        def pstat(T):
            P = np.array(T['pulses']); w = np.abs(P[:, 2]); return w.sum(), np.sum(P[:, 1] * w) / w.sum()
        (a0, f0), (ai, fi) = pstat(t0), pstat(ti)
        tr['pulses'] = [[tt, fp * fi / f0, a * ai / a0] for tt, fp, a in tr['pulses']]
        out.append(L)
    return out

if __name__ == '__main__':
    path = sys.argv[1]; m = json.load(open(path))
    m['articulations']['rim']['layers'] = rim_layers(m)
    m['articulations']['side'] = {'source': 'derived from the rim shot with SNRE_720 (Snare 1) cross stick / rim shot change', 'layers': DA.side_layers(m)}
    m['fix'] = m.get('fix', '') + ' + rim shot velocities from Snare 1\'s rim layers, cross stick from Snare 1\'s (tools/derive_arts2.py)'
    json.dump(m, open(path, 'w'))
    print(path.split('/')[-1], 'rim layers', len(m['articulations']['rim']['layers']), 'side layers', len(m['articulations']['side']['layers']))
