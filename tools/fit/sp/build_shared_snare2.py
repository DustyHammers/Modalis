"""Shared snare-2 model: one resonator bank, two articulations (head, rim) over a union of mode slots.
Slots that match between head and rim (median freq within 0.5 %) are the SAME oscillator; the rest are
articulation-only. Each articulation keeps its own per-layer f/d/A/phase on every slot, so a strike from
silence reproduces the separate model exactly; re-strikes add into the same ringing bank."""
import json, numpy as np
H=json.load(open('models/SNRE_722_SPsnare2_DRY7S.json')); R=json.load(open('models/RIM_723_SPsnare2_shot_DRY4S.json'))
def med(m,key): return np.median(np.array([l[key] for l in m['layers']]),0)
fh,fr=med(H,'freq'),med(R,'freq'); dh,dr=med(H,'decay'),med(R,'decay')
pairs=sorted([(abs(fh[i]-fr[j])/fh[i],i,j) for i in range(len(fh)) for j in range(len(fr)) if abs(fh[i]-fr[j])/fh[i]<0.005])
mh={};mr={}
for e,i,j in pairs:
    if i not in mh and j not in mr: mh[i]=j; mr[j]=i
rim_only=[j for j in range(len(fr)) if j not in mr]
K=len(fh)+len(rim_only)
rslot={j:mr[j] for j in mr}; rslot.update({j:len(fh)+k for k,j in enumerate(rim_only)})
def expand(layer,own_slot,fill_f,fill_d):
    F=np.array(fill_f,float).copy(); D=np.array(fill_d,float).copy(); A=np.zeros(K); P=np.zeros(K)
    for src,dst in own_slot.items():
        F[dst]=layer['freq'][src]; D[dst]=layer['decay'][src]; A[dst]=layer['amp'][src]; P[dst]=layer['phase'][src]
    out=dict(layer); out.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist()); return out
fill_f=np.r_[fh,fr[rim_only]]; fill_d=np.r_[dh,dr[rim_only]]
# rim layers: fill head-only slots with head medians; head layers: fill rim-only slots with rim medians
fill_f_r=fill_f.copy(); fill_d_r=fill_d.copy()
hl=[expand(l,{i:i for i in range(len(fh))},fill_f,fill_d) for l in H['layers']]
rl=[expand(l,rslot,fill_f_r,fill_d_r) for l in R['layers']]
out=dict(drum='SNRE_722_SPsnare2_shared',K=K,f0=H.get('f0'),glide_tau=H.get('glide_tau',0.05),layers=hl,
         articulations={'head':{'source':'SNRE_722 SPsnare2 DRY7S','layers':hl},'rim':{'source':'RIM_723 SPsnare2 shot DRY4S','layers':rl}},
         fix='shared snare 2: head + rim shot articulations on one bank')
json.dump(out,open('models/SNRE_722_SPsnare2_shared.json','w'))
print(f'head slots {len(fh)}, rim slots {len(fr)}, shared oscillators {len(mh)}, rim-only {len(rim_only)} -> bank size {K}')
