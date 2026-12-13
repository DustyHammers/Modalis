import sys, numpy as np, subprocess, wave
sys.path.insert(0, '/home/claude/tympanis/prototype')
import engine as E
SR = E.SR; M = '/home/claude/tympanis/resources/models/'
SEC = [
 ('Snare, wires on (Snare 1 model, as now)', M + 'SNRE_720_SPsnare1_shared.json'),
 ('Snare, wires off (Snare 2 model, as now)', M + 'SNRE_722_SPsnare2_shared.json'),
 ('Method check: Snare 1 with the wires taken off by the derivation (compare with the section before)', 'snares_off/SNRE_720_snare1_OFF_derived.json'),
 ('Popcorn Snare, wires on (Snare 4 model, as now)', M + 'SNRE_725_SPsnare4_shared.json'),
 ('Popcorn Snare, wires off (derived)', 'snares_off/SNRE_725_popcorn_OFF_derived.json'),
]
def events():
    ev = [(0.0, 0.35, 'head'), (1.6, 0.65, 'head'), (3.2, 1.0, 'head'), (4.9, 0.85, 'rim'), (6.3, 0.7, 'side')]
    t0, s = 7.6, 60 / 112 / 4
    acc = [1.0, .45, .55, .5, .8, .45, .6, .5, 1.0, .5, .55, .45, .85, .6, .7, .9]
    ev += [(t0 + i * s, a, 'head') for i, a in enumerate(acc)]
    ev += [(t0 + 16 * s, 1.0, 'rim')]
    return ev, t0 + 16 * s + 2.2
out = []; log = []; t = 0.0
for name, path in SEC:
    d = E.ModalDrum(path, variation=True)
    ev, dur = events(); N = int(dur * SR); y = np.zeros(N); cur = 0
    for (te, v, art) in sorted(ev):
        T = int(te * SR); y[cur:T] += d.render(T - cur); cur = T; d.strike(v, art)
    y[cur:] += d.render(N - cur)
    log.append('%5.1f s  %s' % (t, name)); out.append(y); out.append(np.zeros(int(0.8 * SR))); t += dur + 0.8
y = np.concatenate(out); y *= 10 ** (-1 / 20) / np.abs(y).max()
pcm = (np.clip(y, -1, 1) * 32767).astype('<i2')
base = '/home/claude/work/out/45_snares_on_off_popcorn'
with wave.open(base + '.wav', 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', base + '.wav', '-b:a', '320k', base + '.mp3'], check=True)
txt = ['45: Snares on/off and the Popcorn Snare (engine output only; one gain for the whole file).',
       'Each section: head at soft, medium, hard; a rim shot; a side stick; then a 16th-note groove at 112 bpm ending on a rim shot.', ''] + log
open(base + '.txt', 'w').write('\n'.join(txt) + '\n'); print('\n'.join(txt))
