"""A wires-on model from the wires-off one (Kris, 2026-12-12: the wires-on takes' head body arrives 8-10 ms after the
crack, heard as a double onset; the wires-off fit is liked): the reverse of tools/snares_off.py.
 - the body: the wires-off model, every articulation;
 - the wires: each noise band (the same 19 bands) from the wires-on fit, at the same velocity position (layers
   interpolated), its level scaled by that layer's head energy (wires-off / wires-on) so the wires keep their balance
   against the head; its peak time and decay as fitted;
 - the wires' damping of the head: each slot under 1.5 kHz decays at least x (wires-on / wires-off median decay rate
   within a sixth of an octave, the hardest head layers' slots); only ever more damping.
Usage: add_wires.py OFF_SHARED.json ON_SHARED.json OUT.json"""
import sys, json, copy, numpy as np
off, on, out = json.load(open(sys.argv[1])), json.load(open(sys.argv[2])), sys.argv[3]
M = copy.deepcopy(off)
def head_E(L):
    return float(np.sum(np.array(L['amp']) ** 2))
fo = np.array(off['articulations']['head']['layers'][0]['freq']); do = np.array(off['articulations']['head']['layers'][0]['decay'])
fn = np.array(on['articulations']['head']['layers'][0]['freq']); dn = np.array(on['articulations']['head']['layers'][0]['decay'])
def ratio(f):
    a, b = f * 2 ** (-1 / 6), f * 2 ** (1 / 6)
    mo, mn = (fo > a) & (fo < b), (fn > a) & (fn < b)
    if not mo.any() or not mn.any(): return 1.0
    return max(1.0, float(np.median(dn[mn]) / np.median(do[mo])))
log = {}
for art, A in M['articulations'].items():
    LB, LN = A['layers'], on['articulations'][art]['layers']
    for i, L in enumerate(LB):
        p = i / max(1, len(LB) - 1) * (len(LN) - 1); j = int(np.floor(p)); j2 = min(j + 1, len(LN) - 1); w = p - j
        g = (head_E(L) / ((1 - w) * head_E(LN[j]) + w * head_E(LN[j2]))) ** 0.5
        for k, b in enumerate(L['noise']):
            b1, b2 = LN[j]['noise'][k], LN[j2]['noise'][k]
            b['peak_rms'] = g * float(np.exp((1 - w) * np.log(b1['peak_rms'] + 1e-12) + w * np.log(b2['peak_rms'] + 1e-12)))
            b['t_peak'] = (1 - w) * b1['t_peak'] + w * b2['t_peak']
            b['decay'] = float(np.exp((1 - w) * np.log(b1['decay']) + w * np.log(b2['decay'])))
        n = 0
        for s, f in enumerate(L['freq']):
            if f < 1500:
                r = ratio(f)
                if r > 1: L['decay'][s] *= r; n += 1
        log[f'{art}{i}'] = (round(20 * np.log10(g), 1), n)
M['drum'] = M['drum'].replace('off', 'on_from_off') if 'drum' in M else 'copper_on_from_off'
M['fix'] = 'wires-on from the wires-off model: wires from the wires-on fit, the head damped by the wires (add_wires.py)'
json.dump(M, open(out, 'w'))
print('layer: wire level scale dB, slots damped:', log)
print('damping x by band:', {int(f): round(ratio(f), 2) for f in (150, 200, 211, 250, 320, 400, 600, 900, 1300)})
