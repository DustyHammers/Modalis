"""Each file: format, and its hits (onsets where the envelope jumps), peak and level, gap to the next."""
import sys, numpy as np, soundfile as sf
for f in sys.argv[1:]:
    info = sf.info(f); x, sr = sf.read(f, always_2d=True)
    m = np.abs(x).max(1); w = int(0.002 * sr); k = len(m) // w
    env = m[:k * w].reshape(k, w).max(1); thr = env.max() * 10 ** (-40 / 20)
    on = []; i = 0
    while i < k:
        if env[i] > thr and (i == 0 or env[max(0, i - 50):i].max() < env[i] * 10 ** (-20 / 20)):
            on.append(i); i += int(0.3 / 0.002)
        else: i += 1
    print(f.split('/')[-1], f'{info.samplerate} Hz {info.channels} ch {info.subtype} {info.duration:.1f} s', 'L/R corr %.2f' % (np.corrcoef(x[:, 0], x[:, -1])[0, 1]))
    for j, o in enumerate(on):
        s = o * w; e = (on[j + 1] * w) if j + 1 < len(on) else len(x)
        seg = x[s:e]; pk = np.abs(seg).max()
        print(f'   hit {j + 1}: t {s / sr:6.2f} s  peak {20 * np.log10(pk):6.1f} dBFS  rms 50 ms {20 * np.log10(np.sqrt(np.mean(seg[:int(0.05 * sr)] ** 2))):6.1f}  length to next {(e - s) / sr:5.2f} s')
