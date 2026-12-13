"""HIGH's wires-off rim shot (no recording: the file given was a copy of V4's head hit), derived like
tools/snares_off.py derives wires-off models, applied to HIGH's wires-on rim shot:
 - modal decay per f / f_main bin: the median wires on -> off change over every measured pair of this drum
   (LOW's 5 head layers, HIGH's 4, LOW's rim shot), f_main fixed per tuning (175.5 / 231 Hz: the same drum);
 - noise bands' level and decay: LOW's rim shot pair."""
import sys, copy, json, math, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/tools'); sys.path.insert(0, '/home/claude/work/kit79/prototype')
import snares_off as S, engine as E
def fm(p): return float(E.ModalDrum(p, variation=False).f_main)
ON, OFF, TG, OUT = sys.argv[1:5]
on, off, tg = (json.load(open(f'models/{n}.json')) for n in (ON, OFF, TG))
fon, foff, ftg = 175.5, 175.5, 231.0
print('f_main on %.1f off %.1f target %.1f' % (fon, foff, ftg))
res = copy.deepcopy(tg); lon, loff = on['layers'][0], off['layers'][0]
PAIRS = [('SNRE_CU1_copperL_on', 'SNRE_CU2_copperL_off', 175.5), ('SNRE_CU3_copperH_on', 'SNRE_CU4_copperH_off', 231.0), (ON, OFF, 175.5)]
rows = []
for a, b, f in PAIRS:
    A, B = (json.load(open(f'models/{n}.json')) for n in (a, b))
    rows += [S.decay_curve(A['layers'][i], B['layers'][i], f, f) for i in range(min(len(A['layers']), len(B['layers'])))]
c = np.median(np.array(rows), 0); nr = S.noise_ratios(lon, loff)
centres = np.array([math.sqrt(b['lo'] * b['hi']) for b in lon['noise']])
for L in res['layers']:
    k = np.clip(np.searchsorted(S.EDGES, np.array(L['freq']) / ftg, side='right') - 1, 0, len(c) - 1)
    L['decay'] = [float(d * math.exp(c[j])) for d, j in zip(L['decay'], k)]
    for b in L['noise']:
        cen = math.sqrt(b['lo'] * b['hi'])
        j = int(np.argmin(np.abs(np.log(centres / cen)))) if cen >= S.WIRE_HZ else int(np.argmin(np.abs(np.log(centres / fon) - math.log(cen / ftg))))
        b['peak_rms'] = float(b['peak_rms'] * math.exp(nr[j][0])); b['decay'] = float(max(b['decay'] * math.exp(nr[j][1]), 6.91 / S.NOISE_T60_CAP))
print('decay ratio per f/f_main bin:', ' '.join('%.2f' % math.exp(x) for x in c))
res['drum'] = OUT; res['fix'] = tg.get('fix', '') + f' + wires off, derived from {ON} / {OFF} (the LOW tuning\'s rim shot pair)'
json.dump(res, open(f'models/{OUT}.json', 'w')); print('written', OUT)
