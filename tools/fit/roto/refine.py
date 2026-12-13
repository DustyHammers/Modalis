"""Band matching through the engine (as the SP models' noise_match / band_refit did): per 1/3-octave band, the
modes and noise there are set so the engine's hit matches the recording's band levels early (5-20 ms) and in
the ring (20-250 ms): early errors move levels, later errors move decay rates."""
import numpy as np, json, sys, tempfile, os
sys.path.insert(0, '/home/claude/work/roto/tools')
import compare as C, build as B, fit as F_
SR = 44100

def one_layer_json(m, path):
    out = dict(drum='tmp', K=len(m['F']), glide_tau=m['tau'], f0=m['f_main'],
               articulations=dict(head=dict(source='tmp', layers=[B.layer(m, 1.0)])))
    json.dump(out, open(path, 'w'))

def band_of(f):
    for i, (lo, hi) in enumerate(C.BANDS):
        if lo <= f < hi: return i
    return -1

def refine(m, y, iters=16, verbose=False):
    y = y[:int(0.8 * SR)]
    Ly = C.levels(y); ref = Ly.max()
    tmp = tempfile.mktemp(suffix='.json')
    mb = np.array([band_of(f) for f in m['F']])
    nb = np.array([band_of(np.sqrt(b['lo'] * b['hi'])) for b in m['noise']])
    best = None
    m['burst0'] = [b[0] for b in m['burst']]
    for it in range(iters):
        one_layer_json(m, tmp)
        r = C.render(tmp, n=len(y)); Lr = C.levels(r)
        err = Lr - Ly
        ok = Ly > ref - 55
        score = np.median(np.abs(err[:, 0:5][ok[:, 0:5]]))
        if verbose: print(it, 'median |err| %.2f' % score)
        if best is None or score < best[0]:
            best = (score, json.loads(json.dumps({k: (v.tolist() if hasattr(v, 'tolist') else v) for k, v in m.items()})))
        # the contact burst: the first 5 ms
        for j, (lo, hi) in enumerate(F_.BURST_BANDS):
            b = band_of(np.sqrt(lo * hi))
            if False:   # the burst kept as fitted (the 0-5 ms window is matched with the modes)
                m['burst'][j][0] = min(m['burst'][j][0] * 10 ** (-0.5 * err[b, 0] / 20), 2 * m['burst0'][j])
        tc = np.array([0.0025, 0.0125, 0.05, 0.165, 0.425])     # window centres, 0-5, 5-20, 20-80, 80-250, 250-600 ms
        for b in range(len(C.BANDS)):
            w = ok[b, 0:5].astype(float)
            if w.sum() < 2: continue
            X = np.stack([np.ones(5), tc], 1) * w[:, None]
            c, s_ = np.linalg.lstsq(X, err[b, 0:5] * w, rcond=None)[0]
            sel = mb == b
            m['D'][sel] = np.clip(m['D'][sel] + 0.5 * s_ / 8.686, 0.5, 3000)
            m['A'][sel] = m['A'][sel] * 10 ** (-0.5 * c / 20)
            for j in np.where(nb == b)[0]:
                bd = m['noise'][j]
                bd['decay'] = float(np.clip(bd['decay'] + 0.5 * s_ / 8.686, 5, 3000))
                bd['peak_rms'] *= 10 ** (-0.5 * c / 20)
    os.remove(tmp)
    b = best[1]
    for k in ('F', 'D', 'A', 'P'): m[k] = np.array(b[k])
    m['noise'] = b['noise']; m['burst'] = b['burst']; m['score'] = best[0]
    return m

if __name__ == '__main__':
    name = sys.argv[1]
    m, y, yr, res = F_.fit('/home/claude/work/roto/src/%s.npy' % name)
    refine(m, y, verbose=True)
