import sys, numpy as np
sys.path.insert(0, '/home/claude/tympanis/prototype')
import engine as E
SR = E.SR
M = '/home/claude/tympanis/resources/models/'
def hit(path, vel, art='head', dur=1.5):
    d = E.ModalDrum(path, variation=False); d.strike(vel, art); return d.render(int(dur * SR))
def bands(y):
    # octave bands 125 Hz .. 16 kHz, energy in time windows (ms)
    W = [(0, 30), (30, 100), (100, 300), (300, 700), (700, 1500)]
    Y = np.fft.rfft
    out = []
    for a, b in W:
        seg = y[int(a * SR / 1000):int(b * SR / 1000)]
        S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
        f = np.fft.rfftfreq(len(seg), 1 / SR)
        row = []
        for c in [125, 250, 500, 1000, 2000, 4000, 8000, 16000]:
            m = (f >= c / 1.414) & (f < c * 1.414)
            row.append(10 * np.log10(S[m].sum() + 1e-20))
        out.append(row)
    return np.array(out)
ref = M + 'SNRE_722_SPsnare2_shared.json'
der = 'snares_off/SNRE_720_snare1_OFF_derived.json'
on = M + 'SNRE_720_SPsnare1_shared.json'
for art, vels in (('head', (1.0, 0.6, 0.25)), ('rim', (1.0, 0.5)), ('side', (0.9, 0.4))):
    for v in vels:
        R, D, O = bands(hit(ref, v, art)), bands(hit(der, v, art)), bands(hit(on, v, art))
        # level-align on the first window's total (layers are peak-normalised)
        tot = lambda B: 10 * np.log10(np.sum(10 ** (B[0] / 10)))
        D = D + (tot(R) - tot(D)); O = O + (tot(R) - tot(O))
        e_der = np.sqrt(np.mean((D - R) ** 2)); e_on = np.sqrt(np.mean((O - R) ** 2))
        print('%-4s v%.2f  rms band error vs real Snare 2: derived off %.1f dB, Snare 1 as is %.1f dB' % (art, v, e_der, e_on))
