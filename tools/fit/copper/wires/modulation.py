"""Is the wire band's envelope modulated at the head's frequencies? Envelope spectrum of 3-12 kHz, 10-150 ms."""
import sys, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E
from scipy.signal import butter, sosfiltfilt, hilbert
mdir, wav = sys.argv[1], sys.argv[2]
def onset(x): return max(0, int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())) - 22)
def modspec(x, sr, t0=0.01, t1=0.15):
    x = x[onset(x):]
    y = sosfiltfilt(butter(4, [3000, 12000], 'bandpass', fs=sr, output='sos'), x)
    e = np.abs(hilbert(y))[int(t0 * sr):int(t1 * sr)]
    e = e / np.exp(np.polyval(np.polyfit(np.arange(len(e)), np.log(e + 1e-9), 2), np.arange(len(e))))  # remove the decay
    e -= e.mean(); n = 1 << 16
    S = np.abs(np.fft.rfft(e * np.hanning(len(e)), n)); f = np.fft.rfftfreq(n, 1 / sr)
    base = np.median(S[(f > 50) & (f < 1500)])
    out = {}
    for lo, hi in ((150, 260), (260, 360), (360, 600), (600, 1000)):
        m = (f > lo) & (f < hi); k = np.argmax(S[m]); out[f'{lo}-{hi}'] = (round(f[m][k]), round(20 * np.log10(S[m][k] / base), 1))
    # depth: how much of the envelope is modulation (rms of the detrended envelope)
    return out, round(float(np.std(e)), 2)
for tag, name, take, vs in (('on', 'SNRE_CM1_copperM_on_shared', 'SNRE_CM1_copperM_on', ('v1', 'v2', 'v3', 'v4')),):
    for v in vs:
        x, sr = sf.read(f'{wav}/{take}_{v}.wav'); print('TAKE ', tag, v, *modspec(x if x.ndim == 1 else x[:, 0], sr))
    for vel in (127, 100, 80, 60):
        d = E.ModalDrum(f'{mdir}/{name}.json', variation=False); d.strike(vel / 127, 'head')
        print('MODEL', tag, vel, *modspec(d.render(int(0.6 * E.SR)), E.SR))
print('(peak freq Hz, dB above the envelope spectrum median 50-1500 Hz) ; envelope modulation depth')
