import json, subprocess, sys, numpy as np, soundfile as sf
H = sys.argv[1]
base = {'tom1': 8, 'tom2': 9, 'tom3': 10, 'tom4': 11}
parts = []
for row, d0 in base.items():
    for off in (-4, -2, 0, 2):
        seq = {'sample_rate': 48000, 'block': 256, 'duration': 2.6,
               'events': [[0.05, row, 112], [1.3, row, 90]],
               'params': {f'{row}_size': d0 + off}}
        json.dump(seq, open('seq.json', 'w'))
        out = subprocess.run([H, 'render', 'seq.json', 'part.wav'], capture_output=True, text=True).stdout.strip()
        y, sr = sf.read('part.wav'); parts += [y, np.zeros((int(0.35 * sr), 2))]
        print(row, f'{d0+off}"', out)
    parts.append(np.zeros((int(0.6 * 48000), 2)))
sf.write('44_tom_depth.wav', np.vstack(parts), 48000, subtype='PCM_16')
