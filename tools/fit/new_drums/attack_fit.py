"""New drums (2026-12-21): fit each layer's stick (or beater) attack, L and R, from the recording, as fit/transient_fit.py
fitted the SP drums' clicks: the click = the recording's first 20 ms minus the model's tones (exact layer, velocity range
0, no noise, no attack), brought to the model's level by a least-squares scale fitted on the tones over 20-300 ms; then
contact pulses + short damped modes + a one-third-octave noise burst (fit_transient). Nothing recorded is kept.
Usage: attack_fit.py IN_MODEL OUT_MODEL DRUM"""
import sys, json, copy, numpy as np, soundfile as sf
sys.path.insert(0, '/home/claude/work/newdrums/fit')
from transient_fit import fit_transient, NFIT
sys.path.insert(0, '/home/claude/work/kit79/prototype')
sys.modules.pop('engine', None)
import engine as E
from engine import BURST_BANDS
src, dst, drum = sys.argv[1:4]; SR = E.SR; W = '/home/claude/work/newdrums'
m = json.load(open(src)); nl = len(m['layers'])
info = json.load(open(f'{W}/layers_info.json'))[drum]['layers']; pk = {q['v']: q['peak_dbfs'] for q in info}
G = np.array([10 ** (((pk[i + 1] - pk[1]) - (-30 * (1 - (1 - i / (nl - 1))) ** 1.3)) / 20) for i in range(nl)])
TMP = '/tmp/_af_%s.json' % drum
def on(y): e = np.abs(y); return int(np.argmax(e > 0.02 * e.max()))
mm = copy.deepcopy(m)
for l in mm['layers']:
    for key in ('transient', 'transient_r'): l[key] = None
mm['articulations']['head']['layers'] = mm['layers']; json.dump(mm, open(TMP, 'w'))
rep = []
for i, l in enumerate(m['layers']):
    v = i + 1; t0 = json.load(open(f'{W}/ana/{drum}_v{v}.json'))['t0']
    d = E.ModalDrum(TMP, vel_range_db=0, restrike_damp=True, variation=False, noise_mix=0, use_click=False)
    d.strike(1 - i / (nl - 1), 'head'); YL, YR = d.render2(int(0.4 * SR))
    st = []; clicks = {}
    for ch, key, y in (('L', 'transient', YL), ('R', 'transient_r', YR)):
        x, _ = sf.read(f'{W}/wav{ch}/{drum}_v{v}.wav'); n = int(0.3 * SR)
        xs = x[t0:t0 + n]; ys = y[:n]
        a, b = int(0.02 * SR), n
        c = float(G[i])   # model units per wav unit: the recorded level the tones were fitted at (full_refit's g_lvl)
        r = c * xs - ys; rr = np.zeros(int(0.1 * SR)); rr[:NFIT] = r[:NFIT]
        FD = int(0.005 * SR); rr[NFIT - FD:NFIT] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(FD) / FD)   # faded out over 15-20 ms (no step to fit)
        tr = fit_transient(rr, np.zeros((len(BURST_BANDS), NFIT // 44)))
        l[key] = tr; clicks[key] = r.copy(); st.append(f'{ch}: {len(tr["pulses"])} pulses, {len(tr["modes"])} modes, click {20*np.log10(np.sqrt(np.mean(r[:NFIT]**2))/np.sqrt(np.mean(ys[:NFIT]**2))+1e-12):+.1f} dB re tones')
    l.pop('click', None)
    # the burst, band by band, never louder than the click: render the layer's attack through the engine and turn each
    # burst band down where the attack (pulses + modes + burst) has more energy in it over 0-20 ms than the click
    from scipy.signal import butter as _bu, sosfiltfilt as _sf
    SOSB = [_bu(4, [lo, min(hi, 20000)], 'band', fs=SR, output='sos') for lo, hi in BURST_BANDS]
    cuts = []
    for it in range(4):
        m2 = copy.deepcopy(mm); m2['layers'][i]['transient'] = l['transient']; m2['layers'][i]['transient_r'] = l['transient_r']
        m2['articulations']['head']['layers'] = m2['layers']; json.dump(m2, open(TMP + '2', 'w'))
        d2 = E.ModalDrum(TMP + '2', vel_range_db=0, restrike_damp=True, variation=False, noise_mix=0)
        d2.strike(1 - i / (nl - 1), 'head'); AL, AR = d2.render2(int(0.4 * SR))
        for key, A_, T_ in (('transient', AL - YL, clicks['transient']), ('transient_r', AR - YR, clicks['transient_r'])):
            B = np.array(l[key]['burst'])
            for b, (lo, hi) in enumerate(BURST_BANDS):
                if lo < 900 or B[b, 0] <= 0: continue
                ea = np.sum(_sf(SOSB[b], A_[:2 * NFIT])[:NFIT] ** 2); ec = np.sum(_sf(SOSB[b], T_)[:NFIT] ** 2)
                if i == nl - 1 and it == 0 and key == 'transient': print('   band', lo, 'attack %.1f click %.1f dB' % (10*np.log10(ea+1e-30), 10*np.log10(ec+1e-30)))
                if ea > ec * 1.12: B[b, 0] *= np.sqrt(max(ec / ea, 0.0))
            l[key]['burst'] = B.tolist()
    rep.append(f'v{v}: ' + '; '.join(st))
m['articulations']['head']['layers'] = json.loads(json.dumps(m['layers']))
m['fix'] = m.get('fix', '') + ' + stick attack fitted per layer, L and R (tools/attack_fit.py)'
json.dump(m, open(dst, 'w')); print(drum); print('\n'.join('   ' + x for x in rep), flush=True)
