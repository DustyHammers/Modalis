"""The recordings themselves: each file's layers decoded, softest first, 1.4 s apart, at their stored peak level."""
import sys, os
import numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/roto/tools')
import cdd4
SR = 44100
out_dir = sys.argv[1]
for path in sys.argv[2:]:
    name, L = cdd4.decode(path)
    gap = int(1.4 * SR)
    y = np.zeros(int(0.2 * SR) + gap * (len(L) - 1) + max(len(x) for x in L) + int(0.3 * SR))
    for k, x in enumerate(reversed(L)):            # v1 is the hardest: play softest first
        o = int(0.2 * SR) + k * gap
        y[o:o + len(x)] += x
    y *= 0.89 / np.max(np.abs(y))
    base = os.path.join(out_dir, os.path.basename(path)[:-4].replace(' ', '_') + '_original')
    sf.write(base + '.wav', y, SR, subtype='PCM_16')
    print(name, len(L), 'layers', [round(len(x) / SR, 2) for x in L], 's')
