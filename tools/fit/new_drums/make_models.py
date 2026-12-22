"""New drums (2026-12-22, Kris: "push these changes to the PR", bass drums, Main Snare and gong drum): the repo models
from the approved fits.
- Kick 1, Kick 2, the gong drum: the fitted head models as they are (one articulation).
- The Snare, wires on and wires off: head, rim shot and cross stick, each fitted on its own, become one model with each
  articulation in its own block of slots (head 0..127, rim shot 128..255, cross stick 256..383) and its own stereo
  images. An articulation's table gives the other blocks the other articulation's own tones (frequency, decay, glide
  weight, phase of the same layer) at zero level, so a hit never retunes another articulation's ringing tones.
Usage: make_models.py OUT_DIR"""
import sys, json, copy
W = '/home/claude/work/newdrums/models'; OUT = sys.argv[1]
FIX = ' New model (2026-12-22) fitted from scratch to Kris\'s stereo ladder recording of the drum (7 layers), the way the ' \
      'redone toms were refitted (docs/FITTING.md, "The new kicks, gong drum and Snare"): tones (tools/fit/new_drums/full_refit.py), ' \
      'checked tone by tone against the recording (hf_prune2.py), the stick or beater attack L and R (attack_fit.py), the noise ' \
      'L and R (noise_refit.py)'
def single(src, name, extra=''):
    m = json.load(open(f'{W}/{src}.json')); m['drum'] = name; m['fix'] = FIX + extra
    m['articulations'] = {'head': {'source': name, 'layers': m['layers']}}
    json.dump(m, open(f'{OUT}/{name}.json', 'w')); print('written', name)
single('final_KICK_980_Kick1', 'KICK_980_Kick1')
single('final_KICK_981_Kick2', 'KICK_981_Kick2')
single('final_TOM_985_GongDrum', 'TOM_735_Gong22_stereo')
ARTS = ('head', 'rim', 'side')
def snare(parts, name, extra):
    ms = [json.load(open(f'{W}/{p}.json')) for p in parts]; K = sum(m['K'] for m in ms); nl = len(ms[0]['layers'])
    off = [0]; [off.append(off[-1] + m['K']) for m in ms]
    out = copy.deepcopy(ms[0]); out['K'] = K; out['drum'] = name; out['f0'] = ms[0]['f0']
    out['stereo'] = {'uL': sum((m['stereo']['uL'] for m in ms), []), 'uR': sum((m['stereo']['uR'] for m in ms), [])}
    arts = {}
    for a, (art, m) in enumerate(zip(ARTS, ms)):
        layers = []
        for i in range(nl):
            l = copy.deepcopy(m['layers'][i])
            for k in ('freq', 'decay', 'glide_w', 'phase', 'amp'):
                l[k] = sum(([0.0] * m2['K'] if (k == 'amp' and b != a) else list(m2['layers'][i][k])
                            for b, m2 in enumerate(ms)), [])
            layers.append(l)
        arts[art] = {'source': f'{name} ({art}: {parts[a]})', 'layers': layers}
    out['articulations'] = arts; out['layers'] = arts['head']['layers']
    out['fix'] = FIX + ' + head, rim shot and cross stick fitted separately, each in its own block of 128 slots ' \
        '(tools/fit/new_drums/make_models.py)' + extra
    json.dump(out, open(f'{OUT}/{name}.json', 'w')); print('written', name, 'K', K)
snare(('dm_SNRE_990_MainOn_head', 'dm_SNRE_990_MainOn_rim', 'final_SNRE_990_MainOn_side'), 'SNRE_990_Main_on',
      ' + head and rim shot: tones 0.7-4 kHz no longer ringing than the recording at their pitch (decay_match.py, Kris 2026-12-22)')
snare(('dm_SNRE_991_MainOff_head', 'bl_SNRE_991_MainOff_rim', 'final_SNRE_991_MainOff_side'), 'SNRE_991_Main_off',
      ' + head and rim shot: tones 0.7-4 kHz and noise bands no longer ringing than the recording (decay_match.py, Kris 2026-12-22)'
      ' + the rim shot\'s layer 4 blended from layers 3 and 5 (blend_layer.py, Kris 2026-12-22)')
