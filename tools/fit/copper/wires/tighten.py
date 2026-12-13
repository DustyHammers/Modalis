"""Tighter than recorded: the current wires-on model with its wires taken x steps tighter (0 = as now).
Per wire noise band (centre fc): decay rate x (1 + k x), k 0.8 under 1 kHz, 0.5 to 4 kHz, 0.35 above (the low buzz goes
first); peak time / (1 + 0.5 x) (the wires answer sooner); under 1 kHz the level 2 x dB down. The body: slots under
600 Hz decay x (1 + 0.12 x) (tighter wires load the head more). Every articulation. Plugin's wire sustain applied
(noise decay rates / 1.15) so step 0 is the plugin's tightest setting.
Usage: tighten.py ON_MODEL x OUT"""
import sys, json, numpy as np
M = json.load(open(sys.argv[1])); x = float(sys.argv[2])
for A in M['articulations'].values():
    for L in A['layers']:
        for b in L['noise']:
            fc = np.sqrt(b['lo'] * b['hi']); k = 0.8 if fc < 1000 else 0.5 if fc < 4000 else 0.35
            b['decay'] = b['decay'] / 1.15 * (1 + k * x)
            b['t_peak'] = b['t_peak'] / (1 + 0.5 * x)
            if fc < 1000: b['peak_rms'] *= 10 ** (-2 * x / 20)
        f = np.array(L['freq']); d = np.array(L['decay']); d[f < 600] *= 1 + 0.12 * x; L['decay'] = d.tolist()
json.dump(M, open(sys.argv[3], 'w'))
