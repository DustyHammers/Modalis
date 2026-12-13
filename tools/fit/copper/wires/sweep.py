import sys, json; sys.path.insert(0, 'tools'); import wiresim as W, numpy as np
from scipy.signal import butter, sosfiltfilt
m = '/home/claude/work/copper/med/v3e/models/SNRE_CM2_copperM_off_shared.json'
def lv(x, t0, t1, lo=150, hi=300):
    x = sosfiltfilt(butter(4, [lo, hi], 'bandpass', fs=44100, output='sos'), x); return 10 * np.log10(np.mean(x[int(t0 * 44100):int(t1 * 44100)] ** 2) + 1e-20)
for a in sys.argv[1:]:
    P = json.loads(a); y, pp = W.render(m, P.pop('vel', 1.0), P, parts=True); h = pp['head']; ref = lv(h, 0, 0.02)
    print(a, 'off', [int(pp['sep'][int(t * 44100)]) for t in (0.005, 0.02, 0.05, 0.1, 0.2, 0.4)], 'u %.2f' % np.nanmax(np.abs(pp['u'])),
          'body@40/80/150/300', [round(lv(h, t, t + 0.01) - ref, 1) for t in (0.04, 0.08, 0.15, 0.3)],
          'mid@80/150/300', [round(lv(h, t, t + 0.01, 300, 1000) - ref, 1) for t in (0.08, 0.15, 0.3)],
          'hi2-8k@20/80/200', [round(lv(h, t, t + 0.01, 2000, 8000) - ref, 1) for t in (0.02, 0.08, 0.2)])
