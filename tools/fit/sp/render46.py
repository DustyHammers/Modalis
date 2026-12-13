import sys, numpy as np, subprocess, wave
sys.path.insert(0, '/home/claude/tympanis/prototype')
import engine as E
SR = E.SR; M = '/home/claude/tympanis/resources/models/'
def make(name, on_path, off_path, title):
    on, off = E.ModalDrum(on_path, variation=True), E.ModalDrum(off_path, variation=True)
    ev = []; log = []; t = 0.0
    # single hits, switch flipped before each: on, off
    for v, art, lab in ((0.35, 'head', 'soft'), (0.65, 'head', 'medium'), (1.0, 'head', 'hard'), (0.85, 'rim', 'rim shot'), (0.7, 'side', 'side stick')):
        for sw in ('on', 'off'):
            ev.append((t, v, art, sw)); log.append('%5.1f s  %-10s wires %s' % (t, lab, sw)); t += 1.7
    # groove, the switch flipped every bar (ringing hits keep ringing; the next hit plays the new state)
    t += 0.6; s = 60 / 112 / 4
    acc = [1.0, .45, .55, .5, .8, .45, .6, .5, 1.0, .5, .55, .45, .85, .6, .7, .9]
    for bar in range(6):
        sw = 'on' if bar % 2 == 0 else 'off'
        log.append('%5.1f s  groove bar %d   wires %s' % (t, bar + 1, sw))
        for i, a in enumerate(acc):
            ev.append((t + i * s, a, 'rim' if (bar % 2 == 1 and i == 15) else 'head', sw))
        t += 16 * s
    dur = t + 2.5; N = int(dur * SR); y = np.zeros(N); cur = 0
    for (te, v, art, sw) in sorted(ev):
        T = int(te * SR); y[cur:T] += on.render(T - cur) + off.render(T - cur); cur = T
        (on if sw == 'on' else off).strike(v, art)
    y[cur:] += on.render(N - cur) + off.render(N - cur)
    y *= 10 ** (-1 / 20) / np.abs(y).max()
    base = '/home/claude/work/out/' + name
    with wave.open(base + '.wav', 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(y, -1, 1) * 32767).astype('<i2').tobytes())
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', base + '.wav', '-b:a', '320k', base + '.mp3'], check=True)
    open(base + '.txt', 'w').write(title + '\n(engine output only; one gain for the whole file)\n\n' + '\n'.join(log) + '\n')
    print(name); print('\n'.join(log))
make('46a_snare_switch_on_off', M + 'SNRE_720_SPsnare1_shared.json', M + 'SNRE_722_SPsnare2_shared.json',
     '46a: Snare, the Snares On/Off switch (On = Snare 1 model, Off = Snare 2 model, both as now, same settings)')
make('46b_popcorn_on_off', M + 'SNRE_725_SPsnare4_shared.json', 'snares_off/SNRE_725_popcorn_OFF_derived.json',
     '46b: Popcorn Snare, wires on (Snare 4 model as now) and off (derived)')
