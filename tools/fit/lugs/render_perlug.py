"""Render the per-lug prototype through the prototype engine (stereo), one engine instance per hit (each hit's strike
angle wanders, so each gets its own projection). Usage: render_perlug.py MODEL OUT.wav SETTINGS.json"""
import sys, os, json, tempfile, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit80/prototype'); sys.path.insert(0, '/home/claude/work/lug')
import engine as E, perlug

model, outp, setp = sys.argv[1], sys.argv[2], sys.argv[3]
S = json.load(open(setp))
m = json.load(open(model))
N = S['lugs']; clock = np.array(S['lug_clock'], float)          # lug positions, o'clock seen from the throne (12 = far side)
lug_ang = clock / 12 * 2 * np.pi
stick = np.pi                                                  # the stick lands toward the drummer (6 o'clock)
SR = E.SR; rng = np.random.default_rng(7)
total = S['duration']; L = np.zeros(int(total * SR) + SR); R = np.zeros_like(L)
tmpd = tempfile.mkdtemp()
# slack: the fundamental's decay rate up by S['slack_quarter'] (0.15) with one lug a quarter turn off, as the square of
# the head's unevenness beyond that
one = [-1.0] + [0.0] * (N - 1)
U1 = perlug.build(m, one, stick, 0.35, lug_offset=float(lug_ang[0]), slack=1.0)[1]['U2']
slack = S.get('slack_quarter', 0.15) / U1; print('slack', round(slack, 3))
for blk in S['blocks']:
    turns = np.zeros(N)
    for c, t in blk['turns'].items(): turns[int(np.argmin(np.abs(clock - float(c))))] = t
    for t0 in blk['hits']:
        ang = stick + rng.normal(0, 0.15)
        mm, info = perlug.build(m, list(turns), ang, 0.35, lug_offset=float(lug_ang[0]), slack=slack, cap=S.get('cap', 64))
        p = os.path.join(tmpd, os.path.basename(model)); json.dump(mm, open(p, 'w'))
        d = E.ModalDrum(p, restrike_damp=True, variation=False)
        d.strike(S.get('vel', 110) / 127)
        n = int(S.get('ring', 3.0) * SR); l, r = d.render2(n)
        i = int(t0 * SR); L[i:i + n] += l[:len(L) - i]; R[i:i + n] += r[:len(R) - i]
        print('   hit peak %.1f dBFS' % (20 * np.log10(max(np.abs(l).max(), np.abs(r).max()))))
        print(blk['name'], t0, 'tones', info['tones'], 'fundamental', info['fund_cents'], 'pair', info.get('pair'), flush=True)
y = np.stack([L, R], 1)[:int(total * SR)]
pk = np.max(np.abs(y)); print('peak %.1f dBFS' % (20 * np.log10(pk)))
sf.write(outp, y, SR, subtype='FLOAT')
