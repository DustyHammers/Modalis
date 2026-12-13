"""Rim shot partials capped to the recording (Kris, 2026-12-12: "these resonances don't exist in the rimshot
recordings"). Found: v2b's rim shots have 6-16 tonal resonances 10-25 dB over the recording late in the hit
(tools/extra_res.py). As band_refit's RCAP caps head slots to the original's local decay, every slot of the
recorded rim shot layer is capped to the recording's own decay at its frequency: the slowest a narrow band
around it (+-1.5 STFT bins, 5.4 Hz resolution) falls over 30-900 ms, where above the recording's floor + 6 dB
(times ALLOW: 1.0, or 1.25 for HIGH's wires-off rim shot, derived from the wires-on recording; wires off rings
about 1.2x longer on this drum). A band that never clears the floor caps the slot at 0.15 s.
Then the softer rim layers and the cross stick are derived again (derive_arts2.py), with every partial ringing
no longer than in the hardest rim shot (a mode dies the same however hard it is struck) and no band louder
than in it. Before that, a closed loop: any slot still standing out late by more than 6 dB over the recording
rings shorter, until none does; a noise band (wires) standing out the same way decays faster.
Usage: cap_rim.py <model in> <model out> <rim recording> [ALLOW]"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work'); sys.path.insert(0, '/home/claude/work/copper/pipe/tools')
from modal import onset
src, dst, wav = sys.argv[1:4]; ALLOW = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
SR = 44100; x, _ = sf.read(wav); x = x[onset(x):]
N, H = 8192, 1024; win = np.hanning(N)
fr = [np.abs(np.fft.rfft(x[i:i + N] * win)) for i in range(0, len(x) - N, H)]
S = 20 * np.log10(np.array(fr) + 1e-9); t = (np.arange(len(fr)) * H + N / 2) / SR; f = np.fft.rfftfreq(N, 1 / SR)
floor = np.median(S[-4:], 0)
def rec_decay(fq):
    k = int(round(fq / f[1])); band = S[:, max(k - 1, 0):k + 2].max(1); fl = floor[max(k - 1, 0):k + 2].max()
    ok = (t >= 0.03) & (t <= 0.9) & (band > fl + 6)
    if ok.sum() < 3: return 6.91 / 0.15
    slope = np.polyfit(t[ok], band[ok], 1)[0]          # dB per s
    return max(-slope / 8.686, 6.91 / 3.0)
m = json.load(open(src)); A = m['articulations']; R0 = A['rim']['layers'][0]; n = 0
for k, (fq, d, a) in enumerate(zip(R0['freq'], R0['decay'], R0['amp'])):
    if a <= 0: continue
    dm = rec_decay(fq) / ALLOW
    if d < dm: R0['decay'][k] = dm; n += 1
# closed loop: any slot still standing out in the late spectrum (0.15-0.9 s, level-matched over 0-100 ms) by more
# than 6 dB over the recording near its frequency rings shorter (x 1.4 decay rate per round), up to 8 rounds
sys.path.insert(0, '/home/claude/work/kit79/prototype'); from engine import ModalDrum
from scipy.ndimage import maximum_filter1d
import os; TMP = f'/tmp/cu/cap_{os.getpid()}.json'
def late(y): s_ = y[int(.15 * SR):int(.9 * SR)]; M = 1 << 16; return 20 * np.log10(np.abs(np.fft.rfft(s_ * np.hanning(len(s_)), M)) + 1e-9)
Xl = maximum_filter1d(late(x), 9); fl_ = np.fft.rfftfreq(1 << 16, 1 / SR); rounds = 0
for it in range(8):
    json.dump(m, open(TMP, 'w')); e = ModalDrum(TMP, vel_range_db=0, variation=False); e.strike(1.0, art='rim'); y = e.render(int(1.0 * SR)); y = y[onset(y):]
    y *= np.sqrt(np.sum(x[:int(.1 * SR)] ** 2) / np.sum(y[:int(.1 * SR)] ** 2)); ex = late(y) - Xl; hit = 0
    for k, (fq, a) in enumerate(zip(R0['freq'], R0['amp'])):
        if a <= 0 or fq > 15000: continue
        j = int(round(fq / fl_[1])); exc = ex[max(j - 3, 0):j + 4].max()
        if exc > 6: R0['decay'][k] *= 1.4; hit += 1
    for b in R0['noise']:                              # the wires and other noise after the rim shot, the same rule by band
        sel = (fl_ >= b['lo']) & (fl_ < b['hi'])
        if sel.any() and np.median(ex[sel]) > 6 and np.percentile(ex[sel], 90) > 8: b['decay'] *= 1.4; hit += 1
    rounds += 1
    if hit == 0: break
os.remove(TMP)
A['rim']['layers'] = [R0]
m['fix'] = m.get('fix', '') + f' + rim shot partials capped to the recording\'s local decay (cap_rim.py, {n} slots)'
json.dump(m, open(dst, 'w'))
import derive_arts2 as D2, derive_arts as DA
_change = D2.change
def change(La, Lb):
    lv, dd = _change(La, Lb); return np.minimum(lv, 0.0), np.maximum(dd, 0.0)   # softer: never rings longer, never louder in any band
D2.change = change
_side = DA.side_layers
m = json.load(open(dst)); m['articulations']['rim']['layers'] = D2.rim_layers(m)
side = DA.side_layers(m)
for L, R in zip(side, [DA.pick(m['articulations']['rim']['layers'], j / (len(side) - 1)) for j in range(len(side))]):
    L['decay'] = [max(d, r) for d, r in zip(L['decay'], R['decay'])]      # the cross stick rings no longer than the rim shot
m['articulations']['side'] = {'source': 'derived from the capped rim shot with SNRE_720 (Snare 1) cross stick / rim shot change', 'layers': side}
json.dump(m, open(dst, 'w')); print(dst.split('/')[-1][:22], 'slots capped', n, 'loop rounds', rounds)
