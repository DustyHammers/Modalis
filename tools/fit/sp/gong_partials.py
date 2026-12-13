"""Match decay of the gong's strongest partial clusters (60-400 Hz) to the original, measured in the dewarped domain
(where partials are stationary), then re-solve amplitudes."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model
d='TOM_735_SPgongtom1_DRY7S'; path=f'models/{d}.json'
m=json.load(open(path))
def bt60(y,f,t0):
    lo,hi=f*0.95,f*1.05
    sos=butter(2,[lo,hi],'band',fs=SR,output='sos'); e=np.abs(hilbert(sosfiltfilt(sos,y[t0:]))); db=20*np.log10(e/e.max()+1e-12)
    i0=max(int(np.argmax(e)),int(0.15*SR)); seg=db[i0:]
    i1=i0+(np.argmax(seg<seg[0]-25) if np.any(seg<seg[0]-25) else len(seg)-1)
    return -60/np.polyfit(np.arange(i0,i1)/SR,db[i0:i1],1)[0] if i1-i0>3000 else np.nan
for i,l in enumerate(m['layers']):
    v=i+1; x,_=sf.read(f'wav/{d}_v{v}.wav'); t0=onset(x)
    G=[(l['glide_g'],l['glide_tau']),(l['glide_g2'],l['glide_tau2'])]
    xu=np.r_[np.zeros(t0),dewarp2(x,t0,G)]; n_end=len(xu)-int(0.12*SR); xu_m=xu[:n_end]
    F=np.array(l['freq']); D=np.array(l['decay']); A=np.array(l['amp']); use=A>0
    E=A**2/(2*np.maximum(D,.5))
    # clusters of modes within 4 % (60-400 Hz), excluding the main-mode cluster (already matched)
    cand=[k for k in np.argsort(-E) if use[k] and 60<F[k]<400 and abs(np.log(F[k]/41.5))>np.log(1.12)]
    centres=[]
    for k in cand:
        if all(abs(np.log(F[k]/c))>np.log(1.04) for c in centres): centres.append(F[k])
        if len(centres)==6: break
    start=t0+int(0.003*SR); n=min(n_end-start,int(3.0*SR))
    def resolve(D):
        Aa=np.zeros(len(F)); ph=np.zeros(len(F)); a_,p_=ls_amps(xu[start:],F[use],D[use],n); dt=(start-t0)/SR
        Aa[use]=a_*np.exp(D[use]*dt); ph[use]=p_-2*np.pi*F[use]*dt; return Aa,ph
    rep=[]
    for c in centres:
        cl=np.where(use&(np.abs(np.log(F/c))<np.log(1.05)))[0]
        target=bt60(xu_m,c,t0)
        if not np.isfinite(target): continue
        for it in range(3):
            A,ph=resolve(D); y=synth(np.c_[F,D,A,ph],n_end,t0); cur=bt60(y,c,t0)
            if not np.isfinite(cur) or 0.85<cur/target<1.18: break
            D[cl]*=np.clip(cur/target,0.2,5)
        rep.append('%.0fHz %.1f/%.1f'%(c,cur,target))
    A,ph=resolve(D)
    # rebuild residual-derived parts with the warped synthesis
    yu=synth(np.c_[F,D,A,ph],len(xu),t0); y=np.r_[np.zeros(t0),rewarp2(yu[t0:],len(x)-t0,G)]; r=x-y
    nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
    for b in nb: b['decay']=max(b['decay'],6.91/0.35)
    Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
    l.update(decay=D.tolist(),amp=A.tolist(),phase=ph.tolist(),noise=nb,click=click.astype(np.float32).tolist())
    print(f'v{v} partial T60 model/orig:',' '.join(rep),' maxA %.2f'%A.max(),flush=True)
m['fix']='v3: two-stage glide rebuild + partial decay match'
json.dump(m,open(path,'w'))
