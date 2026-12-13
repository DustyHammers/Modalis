"""Soft hits keep the hardest hit's pitch (Kris, 2026-12-12: "a pitch change as the velocity goes downward"): in every
head layer, the slots from 1.33 to 1.50 x f_main (the second tone: LOW's 247.6 Hz, moved by the morph) are scaled down
where needed (the fundamental's cluster up by the energy they give up, so the layer's level stays) so their energy against the fundamental's (0.90 to 1.12 x f_main) is no more than in the hardest layer.
Only ever quieter. Usage: even_pitch.py IN.json OUT.json F_MAIN [ARTS, default head]"""
import sys, json, numpy as np
src, out, fm = sys.argv[1], sys.argv[2], float(sys.argv[3])
arts = sys.argv[4].split(',') if len(sys.argv) > 4 else ['head']
M = json.load(open(src))
log = []
for art in arts:
    Ls = M['articulations'][art]['layers']
    def ratio(L):
        f = np.array(L['freq']); a = np.array(L['amp'])
        t = (f > 1.33 * fm) & (f < 1.50 * fm); u = (f > 0.90 * fm) & (f < 1.12 * fm)
        return t, (a[t] ** 2).sum() / max((a[u] ** 2).sum(), 1e-30)
    _, r0 = ratio(Ls[0])
    for i, L in enumerate(Ls[1:], 1):
        t, r = ratio(L)
        if r > r0:
            # the two tones' energy kept: the fundamental's cluster takes what the second tone gives up
            f = np.array(L['freq']); a = np.array(L['amp']); u = (f > 0.90 * fm) & (f < 1.12 * fm)
            Et, Eu = (a[t] ** 2).sum(), (a[u] ** 2).sum()
            # (g^2 Et) / (h^2 Eu) = r0 and g^2 Et + h^2 Eu = Et + Eu
            h2 = (Et + Eu) / (Eu * (1 + r0)); g2 = r0 * h2 * Eu / Et
            g, h = g2 ** 0.5, h2 ** 0.5
            L['amp'] = [x * g if t[j] else x * h if u[j] else x for j, x in enumerate(L['amp'])]
            log.append('%s layer %d: second tone %.1f dB, fundamental %+.1f dB' % (art, i, 20 * np.log10(g), 20 * np.log10(h)))
M['fix'] = M.get('fix', '') + '; soft hits keep the hardest hit\'s pitch (even_pitch.py: the 1.33-1.50 x f_main tone no stronger against the fundamental than in the hardest layer)'
json.dump(M, open(out, 'w'))
print(src.split('/')[-1], '; '.join(log) if log else 'no change')
