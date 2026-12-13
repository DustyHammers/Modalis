import sys, json, copy, os, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
p, art, vel = sys.argv[1], sys.argv[2], float(sys.argv[3]); M = json.load(open(p))
def env(y):
    n = int(.0015*E.SR); return 20*np.log10(np.sqrt(np.convolve(y**2, np.ones(n)/n, 'same'))+1e-12)
def render(m, **kw):
    q = '/tmp/ph_%d.json' % os.getpid(); json.dump(m, open(q, 'w'))
    d = E.ModalDrum(q, variation=False, **kw); d.strike(vel, art); return d.render(int(.02*E.SR))
def keep(parts):
    m = copy.deepcopy(M)
    for L in m['articulations'][art]['layers']:
        tr = L['transient']
        for k in ('pulses', 'modes', 'burst'):
            if k not in parts: tr[k] = []
        if 'noise' not in parts:
            for b in L['noise']: b['peak_rms'] = 1e-9
    return m
full = env(render(M)); ref = full.max(); y0 = render(keep(()), noise_mix=0)
rows = [('all', full)]
for k in ('pulses', 'modes', 'burst'): rows.append((k, env(render(keep((k,)), noise_mix=0) - y0)))
rows.append(('noise', env(render(keep(('noise',))) - y0))); rows.append(('ring only', env(y0)))
for lab, e in rows: print('  %-10s' % lab, ' '.join('%4.0f' % (e[int(k*E.SR/1000)] - ref) for k in range(18)))
