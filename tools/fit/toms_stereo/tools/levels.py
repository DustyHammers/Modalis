"""Tom redo (2026-12-20): the layers' recorded level steps kept. The layers were peak-normalised, so the engine's
velocity curve (gain = -30 (1-vel)^1.3 dB at its default range) set their levels; the recordings, hit at the same
velocities on every tom, step 0 / -3.7 / -6.7 / -11 / -13.5 / -19.5 / -22.8 dB. Each layer's modes and noise layer
are scaled so the engine at its default range gives the recorded level at that layer's velocity."""
import sys, json, numpy as np
info=json.load(open('layers_info.json'))
for d in sys.argv[1:]:
    path=f'models/{d}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L)
    if m.get('levels_kept'): print(d,'already done'); continue
    pk={l['v']:l['peak_dbfs'] for l in info[d]['layers']}; out=[]
    for i,l in enumerate(L):
        v=i+1; vel=1-i/(nl-1); rec=pk[v]-pk[1]; eng=-30*(1-vel)**1.3; g=10**((rec-eng)/20)
        l['amp']=(np.array(l['amp'])*g).tolist()
        for b in l['noise']: b['peak_rms']*=g
        out.append('v%d %+.1f dB'%(v,rec-eng))
    m['levels_kept']=True; m['fix']=m.get('fix','')+' + recorded layer levels kept (tools/levels.py)'
    json.dump(m,open(path,'w')); print(d,' '.join(out))
