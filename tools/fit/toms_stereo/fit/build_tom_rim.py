"""Tom rim shots (no source samples): synthesized from physics + the snare-2 rim shot (Kris: nearly identical to its original).
rim shot = head struck near the edge (r 0.9: engine Bessel mode shapes) + hoop/shell partials + hoop crack.
 - head part: the tom's own head layer (vel 1, .67, .33, 0), each slot x strike gain at r 0.9, x the snare's rim/head level ratio
 - hoop/shell partials: snare 2's rim-only slots, frequency scaled to the tom: below 2 kHz x(14/D) (shell), above x(14/D)^2
   (hoop ring bending), decay rates scaled with frequency (constant Q); level relative to the head as on the snare; no glide
 - hoop crack: snare 2's modelled rim transient, its modes scaled the same way
 - noise: the tom head's own noise layer (the snare's wire noise is not carried over)"""
import sys, json, numpy as np; sys.path.insert(0,'/home/claude/work/tomredo/fit')
import engine as N
DON='models/SNRE_722_SPsnare2_shared.json'
def scale_f(f,D):
    f=np.asarray(f,float); return np.where(f<2000,f*(14/D),f*(14/D)**2)
def build(tom):
    path=f'models/{tom}.json'; m=json.load(open(path)); assert 'articulations' not in m, 'already has articulations'
    D=N.NATIVE_IN[next(k for k in N.NATIVE_IN if tom.startswith(k))]
    dn=json.load(open(DON)); H=dn['articulations']['head']['layers']; R=dn['articulations']['rim']['layers']
    Kd=len(json.load(open('models/SNRE_722_SPsnare2_DRY7S.json'))['layers'][0]['freq'])     # donor head slots; above = rim-only
    ro=np.array([k for k in range(Kd,len(H[0]['freq'])) if max(l['amp'][k] for l in R)>0])   # rim-only slots (not the side-stick ones)
    L=m['layers']; K=len(L[0]['freq']); n_ro=len(ro); K2=K+n_ro
    e=N.ModalDrum(path); e.strike_pos=0.9; sg=e._strike_gain(); e.strike_pos=N.NATIVE_STRIKE
    rim_layers=[]
    for j,(hi,di) in enumerate(((0,0),(2,2),(4,4),(6,6))):          # tom layer, donor head layer at the same velocity
        rj=R[j]; hl=L[hi]; dh=H[di]
        Ad_head=np.array(dh['amp'][:Kd]); Ad_rimshared=np.array(rj['amp'][:Kd]); Ad_ro=np.array(rj['amp'])[ro]
        lvl_ratio=np.sqrt(np.sum(Ad_rimshared**2)/max(np.sum(Ad_head**2),1e-20))     # head part of a rim shot vs a plain hit
        ro_ratio=np.sqrt(np.sum(Ad_ro**2))/max(np.sqrt(np.sum(Ad_head**2)),1e-20)    # hoop/shell partials vs a plain hit
        Ah=np.array(hl['amp'])*sg*lvl_ratio; Ph=np.array(hl['phase'])+np.where(Ah<0,np.pi,0.0); Ah=np.abs(Ah); head_norm=np.sqrt(np.sum(np.array(hl['amp'])**2))
        Fr=scale_f(np.array(rj['freq'])[ro],D); Dr=np.array(rj['decay'])[ro]*(Fr/np.array(rj['freq'])[ro])
        Ar=Ad_ro/max(np.sqrt(np.sum(Ad_ro**2)),1e-20)*ro_ratio*head_norm
        lay=dict(hl); lay.update(freq=list(hl['freq'])+Fr.tolist(),decay=list(hl['decay'])+Dr.tolist(),amp=Ah.tolist()+Ar.tolist(),
                                 phase=Ph.tolist()+list(np.array(rj['phase'])[ro]),glide_w=[1.0]*K+[0.0]*n_ro)
        tr=json.loads(json.dumps(rj['transient'])); g=head_norm/max(np.sqrt(np.sum(Ad_head**2)),1e-20)
        tr['modes']=[[float(scale_f(f,D)),d*float(scale_f(f,D))/f,a*g,p] for f,d,a,p in tr['modes']]
        tr['pulses']=[[t0,fp,a*g] for t0,fp,a in tr['pulses']]; tr['burst']=[[pk*g,tp,dd] for pk,tp,dd in tr['burst']]
        lay['transient']=tr; lay['noise']=hl['noise']; rim_layers.append(lay)
    fillF=np.r_[np.median([l['freq'] for l in L],0),np.median([l['freq'][K:] for l in rim_layers],0)]
    fillD=np.r_[np.median([l['decay'] for l in L],0),np.median([l['decay'][K:] for l in rim_layers],0)]
    head_layers=[]
    for l in L:
        h=dict(l); h.update(freq=list(l['freq'])+fillF[K:].tolist(),decay=list(l['decay'])+fillD[K:].tolist(),amp=list(l['amp'])+[0.0]*n_ro,phase=list(l['phase'])+[0.0]*n_ro)
        head_layers.append(h)
    m['layers']=head_layers; m['articulations']={'head':{'source':tom,'layers':head_layers},'rim':{'source':'synthesized from snare 2 rim shot + tom head at r 0.9','layers':rim_layers}}
    m['K']=K2; m['fix']=m.get('fix','')+' + rim shot articulation synthesized (build_tom_rim.py)'
    json.dump(m,open(path,'w')); return D,K,K2
if __name__=='__main__':
    for t in sys.argv[1:]: print(t,'D %.0f" bank %d -> %d'%build(t))
