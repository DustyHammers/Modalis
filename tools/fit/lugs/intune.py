"""More in tune than recorded (Kris, 2026-12-23): the redone toms' tones come in close groups that beat (the fundamental
as 2-3 tones within about 15 cents, the (1,1) region as 6-11 tones over 70-200 cents): an evenly tensioned head has
each mode as one tone. even(m, a): every close group's tones pulled toward its centre (energy-weighted, in log
frequency) by a (0 = as recorded, the beats (1 - a) times as fast; 1 = one frequency, no beating). Each tone keeps its
level, phase, decay, glide and image, so the hit starts exactly as recorded and keeps its envelope's shape (the fits
use close tones for that too), only without the beating. Groups: tones within 3 % of a neighbour, split at
their widest gaps until none spans more than 60 cents (200 above 1.4x the fundamental: an even head's (1,1) region
is one or two tones, Kris, 2026-12-23: "wider pulls"). a < 0 pushes them apart (a = -1: twice the spread, the beats
twice as fast). bottom=True also merges the second fundamental group (about
1.03-1.07x, likely the bottom head) into the fundamental: the two heads matched."""
import json, copy, numpy as np

SPAN, SPAN_HI, HI_FROM, NEAR = 60.0, 200.0, 1.4, 1.03


def groups(F, E, fmain, floor=1e-4, bottom=False):
    keep = np.where(E > E.max() * floor)[0]; o = list(keep[np.argsort(F[keep])])
    cl = [[o[0]]]
    for k in o[1:]:
        (cl[-1].append(k) if F[k] / F[cl[-1][-1]] < NEAR else cl.append([k]))
    out = []
    def split(c):
        f = F[c]; lim = SPAN_HI if np.exp(np.mean(np.log(f))) >= HI_FROM * fmain else SPAN
        if len(c) < 2 or 1200 * np.log2(f.max() / f.min()) <= lim: out.append(c); return
        g = int(np.argmax(np.diff(np.log(f)))); split(c[:g + 1]); split(c[g + 1:])
    for c in cl: split(sorted(c, key=lambda k: F[k]))
    if bottom:
        fund = [c for c in out if any(abs(F[k] / fmain - 1) < 0.02 for k in c)]
        upper = [c for c in out if all(1.025 <= F[k] / fmain < 1.075 for k in c)]
        if fund and upper:
            merged = sorted(set(fund[0]) | set(k for c in upper for k in c), key=lambda k: F[k])
            out = [c for c in out if c is not fund[0] and c not in upper] + [merged]
    return [c for c in out if len(c) > 1]


def even(m, a, bottom=False):
    out = copy.deepcopy(m); arts = out.get('articulations') or {'head': {'layers': out['layers']}}
    HL = arts['head']['layers']; mid = len(HL) // 2
    F = np.array(HL[mid]['freq']); A = np.array(HL[mid]['amp']); D = np.array(HL[mid]['decay']); E = A ** 2 / np.maximum(D, .5)
    fmain = F[F < 600][np.argmax(E[F < 600])]
    G = groups(F, E, fmain, bottom=bottom)
    ratio = np.ones(len(F))
    for c in G:
        fc = np.exp(np.sum(E[c] * np.log(F[c])) / E[c].sum())
        for k in c: ratio[k] = (fc / F[k]) ** a
    for av in arts.values():
        for L in av['layers']:
            L['freq'] = [float(f * r) for f, r in zip(L['freq'], ratio)]
    if 'articulations' in out: out['layers'] = out['articulations']['head']['layers']
    info = dict(groups=len(G), tones_in_groups=int(sum(len(c) for c in G)),
                energy_in_groups=float(sum(E[c].sum() for c in G) / E[E > E.max() * 1e-4].sum()))
    return out, info
