"""HIGH wires-off: its rim shot derived (no recording) from HIGH's band-matched wires-on rim shot with the
wires-off change measured on this drum (tools/rim_off_derive.py's rule: modal decay per f / f_main bin, the
median over every measured on/off pair; noise bands from LOW's rim shot pair), then put into the HIGH
wires-off shared model in place of the first derivation (slots matched as merge_art does; unused slots dropped)."""
import sys, json, copy, math, numpy as np
sys.path.insert(0, '/home/claude/work/kit79/tools'); sys.path.insert(0, '/home/claude/work')
import snares_off as S, merge_art as MA
M = lambda n: json.load(open(f'models/{n}.json'))
Lon, Loff, Hon, Hoff = M('SNRE_CU1_copperL_on_shared'), M('SNRE_CU2_copperL_off_shared'), M('SNRE_CU3_copperH_on_shared'), M('SNRE_CU4_copperH_off_shared')
rows = []
for a, b, f in ((Lon, Loff, 175.5), (Hon, Hoff, 231.0)):
    A, B = a['articulations']['head']['layers'], b['articulations']['head']['layers']
    rows += [S.decay_curve(A[i], B[i], f, f) for i in range(min(len(A), len(B)))]
rows.append(S.decay_curve(Lon['articulations']['rim']['layers'][0], Loff['articulations']['rim']['layers'][0], 175.5, 175.5))
c = np.median(np.array(rows), 0)
nr = S.noise_ratios(Lon['articulations']['rim']['layers'][0], Loff['articulations']['rim']['layers'][0])
lon0 = Lon['articulations']['rim']['layers'][0]; centres = np.array([math.sqrt(b['lo'] * b['hi']) for b in lon0['noise']])
rim = copy.deepcopy(Hon['articulations']['rim']['layers'][0]); ftg = 231.0
keep = [k for k, a in enumerate(rim['amp']) if a > 0]
for key in ('freq', 'decay', 'amp', 'phase'): rim[key] = [rim[key][k] for k in keep]
k_ = np.clip(np.searchsorted(S.EDGES, np.array(rim['freq']) / ftg, side='right') - 1, 0, len(c) - 1)
rim['decay'] = [float(d * math.exp(c[j])) for d, j in zip(rim['decay'], k_)]
for b in rim['noise']:
    cen = math.sqrt(b['lo'] * b['hi'])
    j = int(np.argmin(np.abs(np.log(centres / cen)))) if cen >= S.WIRE_HZ else int(np.argmin(np.abs(np.log(centres / 175.5) - math.log(cen / ftg))))
    b['peak_rms'] = float(b['peak_rms'] * math.exp(nr[j][0])); b['decay'] = float(max(b['decay'] * math.exp(nr[j][1]), 6.91 / S.NOISE_T60_CAP))
json.dump(dict(drum='RIM_CU4_copperH_off_shot_derived', K=len(keep), layers=[rim]), open('models/RIM_CU4_copperH_off_shot_derived.json', 'w'))
print('decay ratio per bin:', ' '.join('%.2f' % math.exp(x) for x in c))
# HIGH wires-off shared: head only, unused slots dropped, then the derived rim merged in
H = copy.deepcopy(Hoff); del H['articulations']['rim']
hl = H['articulations']['head']['layers']; K0 = len(hl[0]['freq']); used = [k for k in range(K0) if any(l['amp'][k] > 0 for l in hl)]
for l in hl:
    for key in list(l):
        if isinstance(l[key], list) and len(l[key]) == K0 and key != 'noise': l[key] = [l[key][k] for k in used]
H['layers'] = hl; H['K'] = len(used); json.dump(H, open('/tmp/hoff_head.json', 'w'))
print('bank %d, shared with existing %d, new %d -> %d' % MA.merge('/tmp/hoff_head.json', 'models/RIM_CU4_copperH_off_shot_derived.json', 'rim', 'models/SNRE_CU4_copperH_off_shared.json'))
H = M('SNRE_CU4_copperH_off_shared'); H['articulations']['rim']['click_gain'] = 0.0
H['fix'] = H.get('fix', '') + ' + rim shot derived from HIGH wires-on (tools/h_off_rim.py)'
json.dump(H, open('models/SNRE_CU4_copperH_off_shared.json', 'w'))
