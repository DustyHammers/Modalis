"""Evaluate a parameter set (JSON file from fit_wires) with fit_wires' objective (band gains solved again)."""
import sys, json, numpy as np
sys.argv = [sys.argv[0], sys.argv[1], sys.argv[2], sys.argv[3] + '.eval.json', '0'] + sys.argv[3:]
_keep = list(sys.argv)
import copy
src = open('/home/claude/work/copper/wires/tools/fit_wires.py').read().split("x0 = np.array(")[0]
_a = sys.argv; sys.argv = _a[:5]; exec(src); sys.argv = _a
P = json.load(open(sys.argv[5]))['P']; P.update(json.loads(sys.argv[6]) if len(sys.argv) > 6 else {})
EXTRA.update({k: v for k, v in P.items() if k not in NAMES})
P.setdefault('Kc', 1e9); P.setdefault('shape_hf', 0.5); v = pack(P)
err, tabs, g = evaluate(v, final=True)
print('error %.2f' % err, json.dumps(P))
for j, (M, (x, T)) in enumerate(zip(tabs, TK)):
    print(f'take v{j + 1} (model minus take) at {TIMES}')
    for b, row in zip(BANDS, M - T): print(f'  {b[0]:5d}-{b[1]:5d}' + ''.join(f'{v:6.1f}' for v in row))
json.dump(dict(P=P, band_gains=list(map(float, g)), error=err), open(sys.argv[5] + '.eval.json', 'w'), indent=1)
