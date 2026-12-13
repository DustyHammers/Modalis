"""The copper snare's models for the plugin (Kris, 2026-12-12: sound K, Tune +-4 from both recorded tunings):
three tuning points, wires on and off: LOW (the K model fitted at 175.5 Hz), HIGH (the K model at 231 Hz) and MID
(their morph half way, morph.py, w = 0.5, at 201.3 Hz: Tune 0). The plugin plays the nearest point and retunes the
rest with its Tune physics. Slots no articulation plays are dropped."""
import sys, json, copy
sys.path.insert(0, 'tools'); import morph as Mo
K = '/home/claude/work/copper/chosen_K/'
def prune(m):
    arts = m['articulations']; Kn = len(arts['head']['layers'][0]['freq'])
    keep = [k for k in range(Kn) if any(L['amp'][k] > 0 for a in arts.values() for L in a['layers'])]
    for a in arts.values():
        for L in a['layers']:
            for key in ('freq', 'decay', 'amp', 'phase'): L[key] = [L[key][k] for k in keep]
    m['K'] = len(keep); m['layers'] = arts['head']['layers']; return m
sys.path.insert(0, '/home/claude/work/kit79/prototype'); import engine as E, numpy as np, os
def peak(m, art):
    tmp = f'/tmp/cu/g_{os.getpid()}.json'; json.dump(m, open(tmp, 'w')); e = E.ModalDrum(tmp, variation=False); e.strike(1.0, art=art)
    return float(np.abs(e.render(int(0.5 * E.SR))).max())
def side_level(m):
    """The derived cross stick came out 4-10 dB over the head at full velocity (Snare 1's: 1.2 dB under its head);
    every cross-stick layer scaled alike (modes, noise, contact) so its hardest hit peaks 1.2 dB under the head's."""
    g = peak(m, 'head') * 10 ** (-1.2 / 20) / peak(m, 'side')
    for L in m['articulations']['side']['layers']:
        L['amp'] = [a * g for a in L['amp']]
        for b in L['noise']: b['peak_rms'] *= g
        T = L['transient']; T['pulses'] = [[t, f, a * g] for t, f, a in T['pulses']]
        T['modes'] = [[f, d, a * g, ph] for f, d, a, ph in T['modes']]; T['burst'] = [[pk * g, tp, d] for pk, tp, d in T['burst']]
    return 20 * np.log10(g)
def contacts(m):
    """The morph crossfades the two fits' contacts: drop the parts at zero, and keep each layer's 64 strongest contact
    modes (the plugin engine's limit) by energy (a^2 / decay)."""
    for a in m['articulations'].values():
        for L in a['layers']:
            T = L['transient']
            T['pulses'] = [q for q in T['pulses'] if abs(q[2]) > 0]
            md = [q for q in T['modes'] if abs(q[2]) > 0]
            T['modes'] = sorted(sorted(md, key=lambda q: -q[2] ** 2 / max(q[1], 1.0))[:64], key=lambda q: q[0])
out = sys.argv[1]
for wires, (lo, hi) in (('', ('SNRE_CU1_copperL_on_shared', 'SNRE_CU3_copperH_on_shared')), ('_off', ('SNRE_CU2_copperL_off_shared', 'SNRE_CU4_copperH_off_shared'))):
    ML, MH = json.load(open(K + lo + '.json')), json.load(open(K + hi + '.json'))
    mid, stats = Mo.morph(ML, MH, 0.5)
    contacts(mid)
    for a in mid['articulations']:
        for k, v in ML['articulations'][a].items():
            if k != 'layers': mid['articulations'][a].setdefault(k, v)
        mid['articulations'][a]['source'] = 'morph of the LOW and HIGH fits, half way (morph.py)'
    for name, m in (('SNRE_960_Copper14x7_low', ML), ('SNRE_961_Copper14x7_mid', mid), ('SNRE_962_Copper14x7_high', MH)):
        m = prune(copy.deepcopy(m)); m['drum'] = name + wires; sg = side_level(m)
        m['fix'] = (m.get('fix', '') + ' | ' if 'mid' not in name else '') + 'copper snare 14x7, sound K (Kris 2026-12-12)'
        json.dump(m, open(f'{out}/{name}{wires}.json', 'w'))
        print(name + wires, 'K', m['K'], 'side %+.1f dB' % sg, {a: len(v['layers']) for a, v in m['articulations'].items()}, 'pairs/LOW only/HIGH only' if 'mid' in name else '', stats if 'mid' in name else '')
