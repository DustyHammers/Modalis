"""Ring caps for the copper's rim shots, from the model alone: in the hardest rim layer, a slot ringing more than
1.8 x its neighbours (median T60 of the slots within +-1/3 octave) and still within 60 dB of the loudest slot at 0.4 s
is capped at K x that median. The caps hold for every rim layer (as Drum::addRingCap does). Usage: caps.py K OUT.json"""
import json, sys, numpy as np
K = float(sys.argv[1]); R = '/home/claude/work/kit79/resources/models/'
caps = {}
for m in ('SNRE_960_Copper14x7', 'SNRE_960_Copper14x7_off'):
    L = json.load(open(R + m + '.json'))['articulations']['rim']['layers'][0]
    f, a, d = (np.array(L[k]) for k in ('freq', 'amp', 'decay')); t60 = 6.91 / d
    lv = 20 * np.log10(a + 1e-12); late = lv - 8.686 * d * 0.4; top = lv.max()
    for k in range(len(f)):
        nb = (f > f[k] * 2 ** (-1 / 3)) & (f < f[k] * 2 ** (1 / 3)) & (a > 0)
        med = float(np.median(t60[nb]))
        if a[k] > 0 and t60[k] > 1.8 * med and late[k] - top > -60:
            c = round(K * med, 3); key = round(float(f[k]), 1)
            caps[key] = min(caps.get(key, 9e9), c)
out = [[round(fk * 0.997, 2), round(fk * 1.003, 2), c] for fk, c in sorted(caps.items())]
json.dump(out, open(sys.argv[2], 'w')); print(len(out), 'caps:', out)
