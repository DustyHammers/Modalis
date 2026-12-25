"""The Snare's new Wire Tension (Kris, 2026-12-22, S32; the default sound stays the PR's model): the wires-off target the
range moves toward, lined up slot for slot with the committed wires-on model (SNRE_990_Main_on, K 441), the reverse of
onto_off.py. Per articulation (head, rim shot, cross stick, each in its own block of 128 slots) and velocity layer:
 - the slots, their pitch and stereo images are the wires-on model's (one shared bank);
 - each slot's decay is the wires-off model's tone at that pitch (the strongest within 1.5 % in the same block), at most
   the wires-on decay (loosening the wires only takes their damping away) and at least a third of it; a slot with none
   takes the wires-on decay x the median ratio of the matched slots within a third of an octave (at most 1);
 - each slot's start (amplitude and phase) by least squares on the wires-off recording's L and R through the wires-on
   images (3 ms to 0.8 s, model units = the wav x the layer's recorded level), only the slots that layer plays;
 - the noise (L and R bands, the same bands) is the wires-off model's; the stick attack and the edge tones the wires-on
   model's; an edge slot's decay follows the head slot it copies.
 - the cross stick keeps the wires-on starts and decays (fitted onto the wires-on slots its late tail ran 20-35 dB over the
   wires-off model's, with the wires-off decays alone up to 26 dB): only its noise moves;
 - the wires-off rim shot's layer 1 is its layer 3 and layer 4 the blend of 3 and 5, as in the wires-off model.
Usage: onto_on.py ON_MODEL OFF_MODEL OUT"""
import sys, json, copy, numpy as np, soundfile as sf
on_p, off_p, dst = sys.argv[1:4]; W = '/home/claude/work/newdrums'; SR = 44100
on = json.load(open(on_p)); off = json.load(open(off_p)); K = on['K']; nl = len(on['layers'])
uL = np.array([complex(*u) for u in on['stereo']['uL']]); uR = np.array([complex(*u) for u in on['stereo']['uR']])
ARTS = ('head', 'rim', 'side'); DRUM = {'head': 'SNRE_991_MainOff_head', 'rim': 'SNRE_991_MainOff_rim', 'side': 'SNRE_991_MainOff_side'}
T = {}; rep = []
for a, art in enumerate(ARTS):
    blk = np.arange(128 * a, 128 * a + 128)
    info = json.load(open(f'{W}/layers_info.json'))[DRUM[art]]['layers']; pk = {q['v']: q['peak_dbfs'] for q in info}
    for i in range(nl):
        ln, lf = on['articulations'][art]['layers'][i], off['articulations'][art]['layers'][i]
        F = np.array(ln['freq']); Don = np.array(ln['decay']); An = np.array(ln['amp'])
        Ff = np.array(lf['freq']); Df = np.array(lf['decay']); Af = np.array(lf['amp'])
        D = Don.copy(); matched = np.zeros(K, bool); ratio = np.ones(K)
        for k in blk:
            if max(x['amp'][k] for x in on['articulations'][art]['layers']) <= 0: continue
            near = blk[(np.abs(Ff[blk] / F[k] - 1) < 0.015) & (Af[blk] > 0)]
            if len(near):
                j = near[np.argmax(Af[near])]; D[k] = min(max(Df[j], Don[k] / 3), Don[k]); matched[k] = True; ratio[k] = D[k] / Don[k]
        for k in blk[~matched[blk]]:
            nb = matched & (np.abs(np.log2(F / F[k])) < 1 / 6)
            D[k] = Don[k] * min(np.median(ratio[nb]) if nb.any() else 1.0, 1.0)
        amp = np.zeros(K); ph = np.array(ln['phase'], float); act = blk[An[blk] > 0]
        v = i + 1; vs = {('rim', 1): [3], ('rim', 4): [3, 5]}.get((art, v), [v])
        sols = []
        for vv in vs:
            G = 10 ** (((pk[vv] - pk[1]) - (-30 * (1 - (1 - (vv - 1) / (nl - 1))) ** 1.3)) / 20)
            t0 = json.load(open(f'{W}/ana/{DRUM[art]}_v{vv}.json'))['t0']
            xl, _ = sf.read(f'{W}/wavL/{DRUM[art]}_v{vv}.wav'); xr, _ = sf.read(f'{W}/wavR/{DRUM[art]}_v{vv}.wav')
            s0, s1 = int(0.003 * SR), int(0.8 * SR); n = np.arange(s0, s1) / SR
            B = np.exp((-D[act][None, :] + 2j * np.pi * F[act][None, :]) * n[:, None])
            M = np.vstack([np.hstack([(u[act][None, :] * B).real, -(u[act][None, :] * B).imag]) for u in (uL, uR)])
            y = np.r_[xl[t0 + s0:t0 + s1], xr[t0 + s0:t0 + s1]] * G
            lam = 1e-6 * np.mean(np.sum(M * M, 0)); sol = np.linalg.solve(M.T @ M + lam * np.eye(M.shape[1]), M.T @ y)
            sols.append(sol[:len(act)] + 1j * sol[len(act):])
            res = y - M @ sol; rep.append('%s v%d (rec v%d): %d of %d slots matched, decay x%.2f, residual %.1f dB' % (
                art, v, vv, matched[act].sum(), len(act), np.median(ratio[act][matched[act]]) if matched[act].any() else 1, 10 * np.log10(np.sum(res ** 2) / np.sum(y ** 2))))
        s = sols[0] if len(sols) == 1 else np.exp(np.mean([np.log(np.abs(q) + 1e-12) for q in sols], 0)) * np.exp(1j * np.angle(sols[0]))
        amp[act] = np.abs(s); ph[act] = np.angle(s)
        if art == 'side':   # the cross stick's fit on the wires-on slots runs away (late tails up 20-35 dB): its starts stay the wires-on model's
            amp[act] = An[act]; ph[act] = np.array(ln['phase'])[act]; D = Don.copy()
        T[art, i] = dict(D=D[blk], amp=amp, ph=ph, noise=lf['noise'], noise_r=lf['noise_r'])
out = copy.deepcopy(on); Fh = np.array(on['layers'][0]['freq'])
edge_src = [int(np.argmin(np.abs(Fh[:128] - Fh[k]))) for k in range(384, K)]
for a, art in enumerate(ARTS):
    for i in range(nl):
        l = out['articulations'][art]['layers'][i]; d = np.array(l['decay'])
        for b, art2 in enumerate(ARTS): d[128 * b:128 * b + 128] = T[art2, i]['D']
        d[384:] = [T['head', i]['D'][j] for j in edge_src]
        l['decay'] = d.tolist(); l['amp'] = T[art, i]['amp'].tolist(); l['phase'] = T[art, i]['ph'].tolist()
        l['noise'] = copy.deepcopy(T[art, i]['noise']); l['noise_r'] = copy.deepcopy(T[art, i]['noise_r'])
out['layers'] = out['articulations']['head']['layers']; out['drum'] = 'SNRE_992_Main_wire_target'
out['fix'] = ('The Snare\'s Wire Tension target (Kris, 2026-12-22): the wires-off recordings fitted onto the wires-on model\'s '
              'slots (SNRE_990_Main_on, its tones, images and edge tones), so the range moves each slot between the two '
              '(tools/fit/new_drums/onto_on.py); the wires-off model\'s noise. Not a drum of its own: only the range uses it.')
json.dump(out, open(dst, 'w')); print('\n'.join(rep))
