import sys, json, os, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
sys.path.insert(0, os.path.dirname(__file__)); import rim_tight as R
kit = '/home/claude/work/kit79/resources/models/'
def env(y):
    n = int(.0015 * E.SR); e = np.sqrt(np.convolve(y ** 2, np.ones(n) / n, 'same')); return 20 * np.log10(e / e.max() + 1e-9)
for f in sys.argv[1:]:
    M = json.load(open(kit + f + '.json'))
    for opt in ('now', 'A', 'B', 'C'):
        m = M if opt == 'now' else R.apply(M, opt)
        p = '/tmp/opt_%d.json' % os.getpid(); json.dump(m, open(p, 'w'))
        d = E.ModalDrum(p, variation=False); d.strike(1.0, 'rim'); e = env(d.render(int(.02 * E.SR)))
        print(f[:26].ljust(26), opt.ljust(4), ' '.join('%4.0f' % e[int(k * E.SR / 1000)] for k in range(16)))
