import sys, json, copy, os, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
kit = '/home/claude/work/kit79/resources/models/'
f = sys.argv[1]; M = json.load(open(kit + f + '.json'))
def env(y):
    n = int(.0015 * E.SR); e = np.sqrt(np.convolve(y ** 2, np.ones(n) / n, 'same')); return 20 * np.log10(e + 1e-12)
def render(m, **kw):
    p = '/tmp/parts_%d.json' % os.getpid(); json.dump(m, open(p, 'w'))
    d = E.ModalDrum(p, variation=False, **kw); d.strike(1.0, 'rim'); return d.render(int(.02 * E.SR))
full = env(render(M)); ref = full.max()
def keep(parts):
    m = copy.deepcopy(M)
    for L in m['articulations']['rim']['layers']:
        tr = L['transient']
        for k in ('pulses', 'modes', 'burst'):
            if k not in parts: tr[k] = []
        if 'noise' not in parts:
            for b in L['noise']: b['peak_rms'] = 1e-9
    return m
rows = [('all', full)]
for parts, kw in ((('pulses',), dict(noise_mix=0)), (('modes',), dict(noise_mix=0)), (('burst',), dict(noise_mix=0)), (('noise',), {})):
    m = keep(parts); y = render(m, **kw)
    # minus the modes-only body
    y0 = render(keep(()), noise_mix=0); rows.append((parts[0], env(y - y0) if parts[0] != 'noise' else env(y - y0)))
rows.append(('ring only', env(render(keep(()), noise_mix=0))))
for lab, e in rows: print(lab.ljust(10), ' '.join('%4.0f' % (e[int(k * E.SR / 1000)] - ref) for k in range(16)))
