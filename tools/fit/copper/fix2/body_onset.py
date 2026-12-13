import sys, json, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
kit = '/home/claude/work/kit79/resources/models/'
def env(y):
    n = int(.0015 * E.SR); e = np.sqrt(np.convolve(y ** 2, np.ones(n) / n, 'same')); return 20 * np.log10(e / e.max() + 1e-9)
for f in sys.argv[1:]:
    for click in (True, False):
        d = E.ModalDrum(kit + f + '.json', variation=False, use_click=click, noise_mix=1.0 if click else 0.0)
        d.strike(1.0, 'rim'); y = d.render(int(.02 * E.SR))
        e = env(y); print(f[:28].ljust(28), 'click+noise' if click else 'modes only ', ' '.join('%4.0f' % e[int(k * E.SR / 1000)] for k in range(16)))
