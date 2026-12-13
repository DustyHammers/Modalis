"""Noise-band balance along the tension range: per octave, the level over 0-150 ms re the hit's total (hardest head)."""
import sys, json, tempfile, numpy as np
sys.path.insert(0, '/home/claude/work/copper/wires/tools'); import tension2 as T2
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt
ON = json.load(open('/home/claude/work/copper/med/v3e/models/SNRE_CM1_copperM_on_shared.json'))
OFF = json.load(open('/home/claude/work/copper/med/v3e/models/SNRE_CM2_copperM_off_shared.json'))
As = T2.anchors(ON, OFF); PJ = json.load(open(sys.argv[1])); PATH = (PJ['t'], PJ['s'])
OCT = [250, 500, 1000, 2000, 4000, 8000]
print('t      ' + ''.join(f'{c:>7d}' for c in OCT) + '   (dB, 0-150 ms, re all)')
for t in [i / 8 for i in range(9)]:
    p = tempfile.mktemp(suffix='.json'); json.dump(T2.model(As, PATH, t), open(p, 'w'))
    d = E.ModalDrum(p, variation=False); d.strike(1.0, 'head'); s = d.render(int(0.15 * 44100)); tot = np.mean(s ** 2)
    row = [10 * np.log10(np.mean(sosfiltfilt(butter(2, [c / np.sqrt(2), min(c * np.sqrt(2), 20000)], 'bandpass', fs=44100, output='sos'), s) ** 2) / tot) for c in OCT]
    print(f'{t:.3f}  ' + ''.join(f'{v:7.1f}' for v in row))
