"""Render the more-in-tune prototype through the prototype engine. Usage: render_intune.py MODEL OUT.wav
(write OUT.wav outside the repo: no audio in the repo)"""
import sys, os, json, tempfile, numpy as np, soundfile as sf
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', '..', 'prototype')); sys.path.insert(0, HERE)
import engine as E, intune

model, outp = sys.argv[1], sys.argv[2]
m = json.load(open(model)); SR = E.SR
blocks = [('as recorded', 0.0, False), ('in tune (wide groups at one frequency)', 1.0, False),
          ('in tune, bottom head matched', 1.0, True), ('out: spread x1.5, heads apart too', -0.5, True),
          ('out: spread x2, heads apart too', -1.0, True)]
dur = 0.5 + 7.5 * len(blocks) + 1.0
L = np.zeros(int(dur * SR) + SR); R = np.zeros_like(L); tmpd = tempfile.mkdtemp(); t = 0.5
for name, a, bot in blocks:
    mm, info = intune.even(m, a, bottom=bot)
    p = os.path.join(tmpd, os.path.basename(model)); json.dump(mm, open(p, 'w'))
    print(name, 'at %.1f s' % t, info, flush=True)
    for h in range(3):
        d = E.ModalDrum(p, restrike_damp=True, variation=False); d.strike(110 / 127)
        n = int(3.0 * SR); l, r = d.render2(n); i = int((t + 2.3 * h) * SR)
        L[i:i + n] += l[:len(L) - i]; R[i:i + n] += r[:len(R) - i]
    t += 7.5
y = np.stack([L, R], 1)[:int(dur * SR)]
print('peak %.1f dBFS' % (20 * np.log10(np.abs(y).max())))
sf.write(outp, y, SR, subtype='FLOAT')
