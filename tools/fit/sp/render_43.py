import json, subprocess, sys, numpy as np, soundfile as sf
H = sys.argv[1]
drums = ['tom3', 'snare1', 'tom6', 'octo2']
settings = [(0.0, 'even'), (0.5, '5% (old max)'), (1.0, '10% (new max)')]
parts = []
for row in drums:
    for v, lab in settings:
        seq = {'sample_rate': 48000, 'block': 256, 'duration': 3.6,
               'events': [[0.05, row, 112], [1.25, row, 96], [2.45, row, 120]],
               'params': {f'{row}_lug_detune': v}}
        json.dump(seq, open('seq.json', 'w'))
        out = subprocess.run([H, 'render', 'seq.json', 'part.wav'], capture_output=True, text=True).stdout.strip()
        y, sr = sf.read('part.wav'); parts.append(y); parts.append(np.zeros((int(0.4 * sr), 2)))
        print(row, lab, out)
y = np.vstack(parts)
sf.write('43_lug_detune_10pct.wav', y, 48000, subtype='PCM_16')
