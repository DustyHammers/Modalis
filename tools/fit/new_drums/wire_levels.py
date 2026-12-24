"""V3's level tables again, with the stick's transient kept out of the level gain (Kris, 2026-12-23: the rim shot's crack lost
loose; snare_wires.py level_gain). The k tables stay as they are (the copper's, the piccolo's and the Popcorn Snare's as scaled
to follow the Snare's loosening, wires_match_snare.json). Usage: wire_levels.py DRUM ART TABLE_IN OUT.json
(DRUM: snare | copper | piccolo | popcorn; TABLE_IN: its table with 'k')"""
import sys, os, json, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
drum, art, tin, out = sys.argv[1:5]
if drum == 'copper':
    import copper_v3 as V; W = V.W; S = V.Copper3(V.ON, V.OFF, V.OFF, cap=False)
elif drum in ('piccolo', 'popcorn'):
    sys.argv = [sys.argv[0], drum]; import sp_v3 as V; W = V.W; S = W.Snare3(V.ON, V.OFF, V.OFF, cap=False)
else:
    import snare_wires as W; M = os.path.join(W.ROOT, 'resources', 'models')
    S = W.Snare3(os.path.join(M, 'SNRE_990_Main_on.json'), os.path.join(M, 'SNRE_992_Main_wire_target.json'), os.path.join(M, 'SNRE_991_Main_off.json'))
T = json.load(open(tin)); K = T['k'][art]; rows = []
for vi, vel in enumerate(W.VELS):
    l0 = W.loudness(S.base(vel, art, 0.45)); row = []
    for knob in W.KNOBS:
        if knob == W.V0: row.append(1.0); continue
        k = K[vi][int(round((knob - W.V0) / (1 - W.V0) * 10))] if knob > W.V0 else None
        x, _, C = S.raw(knob, vel, art, n=0.45, k=k); row.append(W.level_gain(x, C, l0))
    rows.append(row); print(art, '%.3f' % vel, 'lvl dB', ' '.join('%+.1f' % (20 * np.log10(v)) for v in row), flush=True)
json.dump({'art': art, 'lvl': rows}, open(out, 'w'))
