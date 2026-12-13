"""The rim shot's and cross stick's highs made diffuse (Kris, 2026-12-11: "a distinctive metal on metal sound,
like the steel rim is being hit with a metal rod").
Measured: in this drum's rim shot model 36-39 bank slots above 2 kHz carry 13-15 % of the energy (Snare 1's rim
shot: 2 %), ringing 0.14-0.18 s median; in the derived cross stick 31 %. A few sparse, long, pure partials up
high is what a struck metal bar sounds like; a real hoop with the wires on gives a dense, noisy high band.
  D: for the rim and side articulations only, every bank slot above F_CUT moves into the noise band it falls in,
     energy kept (rms^2 added; the band's decay set so its energy over time is kept; noise T60 at most 1 s);
     contact modes above F_CUT ring at most 30 ms (their energy kept by the amplitude).
  E: D, and the contact (stick on hoop) softer, as wood rather than metal: contact pulses' peak frequency at most
     3 kHz (amplitude x sqrt(fp / 3000): the same energy).
Then, as the engine scales each slot by the strike position's gain (not the noise), every noise band above
F_CUT is set, layer by layer, so the hit's level in that band over 0-300 ms through the engine follows what it was.
  F: E with F_CUT 1200 Hz (environment F_CUT=1200), keeping the copper shell's 883 and 1118 Hz.
Usage: diffuse.py <D|E> <model in> <model out>"""
import sys, os, json, copy, math, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/prototype')
from engine import ModalDrum, SR
from scipy.signal import butter, sosfiltfilt
TMP = f'/tmp/cu/df_{os.getpid()}.json'
F_CUT = float(os.environ.get('F_CUT', 2000))
WIN = [(0.0, 0.02), (0.02, 0.06), (0.06, 0.12), (0.12, 0.3)]; TC = np.array([np.mean(w) for w in WIN])
def band_lv(m, art, li, bands):
    json.dump(m, open(TMP, 'w')); e = ModalDrum(TMP, vel_range_db=0, variation=False)
    nl = len(m['articulations'][art]['layers']); e.strike(1 - li / (nl - 1) if nl > 1 else 1.0, art=art); y = e.render(int(0.3 * SR))
    out = []
    for lo, hi in bands:
        z = sosfiltfilt(butter(3, [lo, min(hi, 20000)], 'band', fs=SR, output='sos'), y)
        out.append([10 * np.log10(np.mean(z[int(a * SR):int(b * SR)] ** 2) + 1e-24) for a, b in WIN])
    return np.array(out)
def calibrate(m0, m):
    """each noise band above F_CUT: level and decay so the hit's band level over 0-300 ms follows what it was"""
    for art in ('rim', 'side'):
        for li, L in enumerate(m['articulations'][art]['layers']):
            idx = [j for j, b in enumerate(L['noise']) if b['hi'] > F_CUT]; bands = [(L['noise'][j]['lo'], L['noise'][j]['hi']) for j in idx]
            ref = band_lv(m0, art, li, bands)
            for it in range(5):
                err = band_lv(m, art, li, bands) - ref
                for j, e in zip(idx, err):
                    c, s_ = np.polyfit(TC, e, 1)[::-1]
                    b = L['noise'][j]; b['decay'] = float(max(b['decay'] + 0.7 * s_ / 8.686, 6.91)); b['peak_rms'] *= float(10 ** (-0.7 * c / 20))
def run(m, opt):
    rep = []
    for art in ('rim', 'side'):
        for L in m['articulations'][art]['layers']:
            F, D, A = (np.array(L[k], float) for k in ('freq', 'decay', 'amp'))
            moved = 0.0; tot = np.sum(A ** 2 / (4 * np.maximum(D, 0.5)))
            for b in L['noise']:
                sel = (F >= max(b['lo'], F_CUT)) & (F < b['hi']) & (A > 0)
                if not sel.any(): continue
                p2 = b['peak_rms'] ** 2; e_noise = p2 / (2 * b['decay']); e_slots = np.sum(A[sel] ** 2 / (4 * D[sel]))
                p2n = p2 + np.sum(A[sel] ** 2) / 2; dn = max(p2n / (2 * (e_noise + e_slots)), 6.91)
                b['peak_rms'] = float(math.sqrt(p2n)); b['decay'] = float(dn); moved += e_slots; A[sel] = 0.0
            L['amp'] = A.tolist()
            tr = L['transient']; dmin = 6.91 / 0.030
            tr['modes'] = [[f, max(d, dmin), a * (math.sqrt(max(d, dmin) / d) if f >= F_CUT else 1.0), p] if f >= F_CUT else [f, d, a, p] for f, d, a, p in tr['modes']]
            if opt in ('E', 'F'):
                tr['pulses'] = [[t, min(fp, 3000.0), a * (math.sqrt(min(fp, 3000.0) / fp))] for t, fp, a in tr['pulses']]
            rep.append(100 * moved / max(tot, 1e-30))
        print(f'  {art}: moved into noise {min(rep):.0f}-{max(rep):.0f} % of the bank energy'); rep = []
    m['fix'] = m.get('fix', '') + f' + rim shot and cross stick highs above {F_CUT:.0f} Hz made diffuse, option {opt} (tools/diffuse.py)'
    return m
if __name__ == '__main__':
    opt, src, dst = sys.argv[1:4]; print(dst.split('/')[-1], opt)
    m0 = json.load(open(src)); m = run(copy.deepcopy(m0), opt); calibrate(m0, m); json.dump(m, open(dst, 'w'))
