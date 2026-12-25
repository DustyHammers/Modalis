"""Strike position on the gong drum (Kris, 2026-12-22, version D; the 18" floor tom TOM_976 as the reference), as run:
 1. snare_edge.py TOM_735_Gong22_stereo.json A.json 3.5: the toms' edge tones (55 new slots from 128).
 2. Matched to the 18" tom's change toward the rim (velocity 0.8, 1-3 kHz and 3-10 kHz against the default hit: the tom
    +10.0 / +7.6 dB at 0.95, the gong A +8.9 / +10.2): the edge amplitudes below 3 kHz x 10^(2.1/20), above x 10^(-3/20)
    (B: +9.8 / +7.7).
 3. Kris: "much less dramatic and reduce in overall level as the strike approaches the rim": the edge amplitudes x 0.5 and
    edge['rim_db'] = -5 (prototype/engine.py: the whole hit 5 dB quieter at 0.95, by the edge weight).
    At 0.95: 1-3 kHz +0.8, 3-10 kHz +1.2, overall -6.4 dB against the default hit (layer 2).
Usage: gong_edge.py A.json OUT.json"""
import sys, json, numpy as np
m = json.load(open(sys.argv[1])); F = np.array(m['layers'][3]['freq'])
A = np.array(m['edge']['amp'], float) * np.where(F < 3000, 10 ** (2.1 / 20), 10 ** (-3.0 / 20))[None, :] * 0.5
m['edge']['amp'] = A.tolist(); m['edge']['rim_db'] = -5.0
json.dump(m, open(sys.argv[2], 'w'))
