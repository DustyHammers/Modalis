"""New drums: the exact-layer ladder of a model (repo engine, stereo, defaults, no hit variation), softest first,
each layer struck at its own velocity (vel = 1 - i/6), the model's recorded level steps (30 dB range, levels kept).
16-bit WAV + MP3 320k, peak -1 dBFS.  Usage: ladder.py MODEL OUT_BASENAME [GAP_S] [ART]"""
import sys, json, numpy as np, soundfile as sf, subprocess
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
src, out = sys.argv[1:3]; gap = float(sys.argv[3]) if len(sys.argv) > 3 else 2.5; art = sys.argv[4] if len(sys.argv) > 4 else 'head'
SR = E.SR; m = json.load(open(src)); nl = len(m['articulations'][art]['layers'])
d = E.ModalDrum(src, variation=False)
Ls, Rs = [], []
for i in reversed(range(nl)):
    d.strike(1 - i / (nl - 1), art); L, R = d.render2(int(gap * SR)); Ls.append(L); Rs.append(R)
L, R = d.render2(int(1.5 * SR)); Ls.append(L); Rs.append(R)
y = np.c_[np.concatenate(Ls), np.concatenate(Rs)]; y *= 10 ** (-1 / 20) / np.abs(y).max()
sf.write(out + '.wav', y, SR, subtype='PCM_16')
subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', out + '.wav', '-b:a', '320k', out + '.mp3'], check=True)
print(out, '%.1f s' % (len(y) / SR))
