"""Prototype renders of the copper snare through prototype/engine.py (engine output only)."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0, 'tools'); sys.path.insert(0, '/home/claude/work/kit79/prototype')
import morph as Mo; from engine import ModalDrum, SR
M = {st: (json.load(open(os.environ.get('MODELDIR', 'models') + f'/SNRE_CU{1 if st == "on" else 2}_copperL_{st}_shared.json')),
          json.load(open(os.environ.get('MODELDIR', 'models') + f'/SNRE_CU{3 if st == "on" else 4}_copperH_{st}_shared.json'))) for st in ('on', 'off')}
_cache = {}
def drum(st, u):
    k = (st, round(u, 3))
    if k not in _cache:
        p = f'/tmp/cu/m_{st}_{u:+.3f}.json'; json.dump(Mo.model_at(*M[st], u), open(p, 'w')); _cache[k] = p
    return ModalDrum(_cache[k], variation=True)
def seq(events, total):
    """events: (time_s, wires, tune, art, vel); one drum instance per (wires, tune), as in the plugin each rings on"""
    out = np.zeros(int(total * SR)); inst = {}
    ev = sorted(events)
    for k, (t, st, u, art, v) in enumerate(ev):
        key = (st, u)
        if key not in inst: inst[key] = [drum(st, u), int(t * SR)]
    # render each instance with its own hits
    for key, (d, _) in inst.items():
        hits = [(int(t * SR), art, v) for (t, st, u, art, v) in ev if (st, u) == key]
        pos = 0; y = np.zeros(len(out))
        for i, (s, art, v) in enumerate(hits):
            if s > pos: y[pos:s] = d.render(s - pos); pos = s
            d.strike(v, art=art)
        y[pos:] = d.render(len(out) - pos); out += y
    return out
def write(name, y, outdir):
    y = y / np.abs(y).max() * 10 ** (-1 / 20)
    w = os.path.join(outdir, name + '.wav'); sf.write(w, y, SR, subtype='PCM_16')
    os.system(f'ffmpeg -loglevel error -y -i "{w}" -b:a 320k "{os.path.join(outdir, name + ".mp3")}"')
    print(name, '%.1f s' % (len(y) / SR))
if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); UL, UH = Mo.UL, Mo.UH
    # 1 heads: velocity rising, LOW and HIGH, wires on then off
    ev = []; t = 0.3
    for st in ('on', 'off'):
        for u in (UL, UH):
            for v in np.linspace(0.25, 1.0, 7): ev.append((t, st, u, 'head', float(v))); t += 0.55
            t += 0.9
    write('Copper_1_heads_velocity_LOW_HIGH_on_off', seq(ev, t + 1.5), out)
    # 2 rim shots rising
    ev = []; t = 0.3
    for st in ('on', 'off'):
        for u in (UL, UH):
            for v in np.linspace(0.3, 1.0, 6): ev.append((t, st, u, 'rim', float(v))); t += 0.7
            t += 0.9
    write('Copper_2_rimshots_velocity_LOW_HIGH_on_off', seq(ev, t + 1.5), out)
    # 3 cross stick rising, wires on, LOW then HIGH
    ev = []; t = 0.3
    for u in (UL, UH):
        for v in np.linspace(0.3, 1.0, 6): ev.append((t, 'on', u, 'side', float(v))); t += 0.5
        t += 0.8
    write('Copper_3_cross_stick_LOW_HIGH', seq(ev, t + 1.2), out)
    # 4 tune -4 .. +4, wires on then off
    ev = []; t = 0.3
    for st in ('on', 'off'):
        for u in range(-4, 5): ev.append((t, st, float(u), 'head', 0.85)); t += 0.75
        t += 1.0
    write('Copper_4_tune_minus4_to_plus4_on_off', seq(ev, t + 1.5), out)
    # 5 a groove at Tune 0, wires on: backbeats, rim shot accents, ghost notes, cross stick bar
    ev = []; bpm = 96; b = 60 / bpm; t0 = 0.3
    for bar in range(4):
        base = t0 + bar * 4 * b; xs = bar == 3
        for beat in (1, 3): ev.append((base + beat * b, 'on', 0.0, 'side' if xs else ('rim' if bar == 1 and beat == 3 else 'head'), 0.9 if not xs else 0.8))
        for g in (0.75, 1.75, 2.5, 3.25, 3.75):
            if not xs: ev.append((base + g * b, 'on', 0.0, 'head', 0.22 + 0.06 * (g % 1 > 0.5)))
    for k, v in enumerate(np.linspace(0.35, 0.95, 8)): ev.append((t0 + 16 * b + k * b / 4, 'on', 0.0, 'head', float(v)))
    ev.append((t0 + 18 * b, 'on', 0.0, 'rim', 1.0))
    write('Copper_5_groove_tune0', seq(ev, t0 + 18 * b + 2.0), out)
