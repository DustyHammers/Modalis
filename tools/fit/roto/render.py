"""Roto-tom prototype renders (engine output only): velocities, rim shots, the octave tuning range, a fill."""
import json, numpy as np, sys, os, subprocess
sys.path.insert(0, '/home/claude/tympanis/prototype'); sys.path.insert(0, '/home/claude/work/roto/tools')
import engine as E
SR = 44100
MD = '/home/claude/work/roto/models'
DRUMS = [('TOM_950_Roto_8tom', '8"'), ('TOM_951_Roto_10tom', '10"'), ('TOM_952_Roto_12tom', '12"')]
OUT = '/home/claude/work/roto/out'
os.makedirs(OUT, exist_ok=True)

def tuned(name, semi):
    """A roto-tom retuned by turning it: the head's modes x r, their decay rates x r (constant Q), the pitch glide
    / r^2 (tension modulation goes as 1/tension); the rim's hoop ring and the stick's crack don't retune."""
    if semi == 0: return '%s/%s.json' % (MD, name)
    m = json.load(open('%s/%s.json' % (MD, name)))
    r = 2 ** (semi / 12)
    K = sum(1 for a in m['articulations']['head']['layers'][0]['amp'] if a != 0)
    for art in m['articulations'].values():
        for L in art['layers']:
            L['freq'] = [f * r if k < K else f for k, f in enumerate(L['freq'])]
            L['decay'] = [d * r if k < K else d for k, d in enumerate(L['decay'])]
            L['glide_g'] = L['glide_g'] / r ** 2
    m['f0'] *= r
    p = '/tmp/%s_%+d.json' % (name, semi)
    json.dump(m, open(p, 'w'))
    return p

def play(events, dur):
    """events: (t, model_path, vel, art)"""
    drums = {}
    for _, p, _, _ in events:
        if p not in drums: drums[p] = E.ModalDrum(p)
    N = int(dur * SR); out = np.zeros(N); cur = 0
    ev = sorted(events, key=lambda e: e[0]); i = 0
    while cur < N:
        nxt = int(ev[i][0] * SR) if i < len(ev) else N
        if nxt > cur:
            for d in drums.values(): out[cur:nxt] += d.render(nxt - cur)
            cur = nxt
        while i < len(ev) and int(ev[i][0] * SR) <= cur:
            drums[ev[i][1]].strike(ev[i][2], art=ev[i][3]); i += 1
    return out

def renders():
    R = {}
    # 1. heads at five velocities, each drum
    ev = []; t = 0.3
    for n, _ in DRUMS:
        for v in (0.2, 0.4, 0.6, 0.8, 1.0):
            ev.append((t, tuned(n, 0), v, 'head')); t += 0.7
        t += 0.6
    R['RotoToms_1_heads_velocity'] = play(ev, t + 1.0)
    # 2. rim shots: head 1.0, then rim .4 .7 1.0, each drum
    ev = []; t = 0.3
    for n, _ in DRUMS:
        ev.append((t, tuned(n, 0), 1.0, 'head')); t += 0.8
        for v in (0.4, 0.7, 1.0):
            ev.append((t, tuned(n, 0), v, 'rim')); t += 0.8
        t += 0.6
    R['RotoToms_2_rimshots'] = play(ev, t + 1.0)
    # 3. the octave: -6 .. +6 semitones in 2s, each drum (head .9, then a rim shot at the ends and the middle)
    ev = []; t = 0.3
    for n, _ in DRUMS:
        for s in (-6, -4, -2, 0, 2, 4, 6):
            ev.append((t, tuned(n, s), 0.9, 'head')); t += 0.75
        for s in (-6, 0, 6):
            ev.append((t, tuned(n, s), 0.9, 'rim')); t += 0.75
        t += 0.6
    R['RotoToms_3_octave_tuning'] = play(ev, t + 1.0)
    # 4. a fill across the three (16ths at 110 bpm), rims on the accents
    ev = []; t = 0.3; step = 60 / 110 / 4
    pat = [(0, 1.0, 'rim'), (0, .6, 'head'), (0, .7, 'head'), (1, .6, 'head'), (1, .9, 'head'), (1, .6, 'head'), (2, .7, 'head'), (2, .6, 'head'),
           (0, .9, 'head'), (0, .5, 'head'), (1, .8, 'head'), (1, .5, 'head'), (2, .9, 'head'), (2, .6, 'head'), (2, .8, 'head'), (2, 1.0, 'rim')]
    for rep in range(2):
        for k, (d, v, a) in enumerate(pat):
            ev.append((t, tuned(DRUMS[d][0], 0), v, a)); t += step
    ev.append((t, tuned(DRUMS[2][0], 0), 1.0, 'head'))
    R['RotoToms_4_fill'] = play(ev, t + 2.0)
    return R

if __name__ == '__main__':
    R = renders()
    g = 0.89 / max(np.abs(x).max() for x in R.values())        # one gain for every file, the loudest at -1 dBFS
    import soundfile as sf
    for k, x in R.items():
        w = '%s/%s.wav' % (OUT, k)
        sf.write(w, np.clip(x * g, -1, 1), SR, subtype='PCM_16')
        subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', w, '-b:a', '320k', w[:-4] + '.mp3'], check=True)
        print(k, '%.1f s' % (len(x) / SR), 'peak %.1f dBFS' % (20 * np.log10(np.abs(x * g).max())))
