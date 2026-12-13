"""Match per-band decay above 450 Hz (octave bands) to the original by scaling slot decays in each band,
re-solving amplitudes with the engine's glide-weighted phase model each pass. Kicks only."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
d=sys.argv[1]; path=f'models/{d}.json'; m=json.load(open(path))
BANDS=[(450,900),(900,1800),(1800,3600),(3600,8000)]
def Wt(t,l): return sum(g*ta*(1-np.exp(-t/ta)) for g,ta in ((l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))) if g>0)
def band_t60(y,lo,hi,t0,n_end):
    sos=butter(3,[lo,hi],'band',fs=SR,output='sos'); e=np.abs(hilbert(sosfiltfilt(sos,y[t0:n_end])))
    e=np.convolve(e,np.ones(220)/220,'same'); db=20*np.log10(e/e.max()+1e-12)
    i0=max(int(np.argmax(e)),int(0.015*SR)); seg=db[i0:]; i1=i0+(np.argmax(seg<seg[0]-25) if np.any(seg<seg[0]-25) else len(seg)-1)
    return -60/np.polyfit(np.arange(i0,i1)/SR,db[i0:i1],1)[0] if i1-i0>300 else np.nan
rep=[]
for i,l in enumerate(m['layers']):
    x,_=sf.read(f'wav/{d}_v{i+1}.wav'); t0=onset(x); n_end=len(x)-int(0.12*SR)
    F=np.array(l['freq']); D=np.array(l['decay']); A=np.array(l['amp']); P=np.array(l['phase']); w=np.array(l['glide_w']); use=A>0
    start=t0+int(0.003*SR); n=min(n_end-start,int(3.0*SR)); t=np.arange(n)/SR+(start-t0)/SR; W=Wt(t,l)
    def solve(D):
        idx=np.where(use)[0]; B=np.empty((n,2*len(idx)))
        for j,k in enumerate(idx):
            ph=2*np.pi*F[k]*(t+w[k]*W); e=np.exp(-D[k]*t); B[:,2*j]=e*np.cos(ph); B[:,2*j+1]=e*np.sin(ph)
        lam=1e-4*np.mean(np.sum(B*B,0)); c=np.linalg.solve(B.T@B+lam*np.eye(B.shape[1]),B.T@x[start:start+n])
        A=np.zeros(len(F)); P=np.zeros(len(F)); A[idx]=np.hypot(c[0::2],c[1::2]); P[idx]=np.arctan2(-c[1::2],c[0::2]); return A,P
    def model(A,P,D):
        tt=np.arange(len(x)-t0)/SR; WW=Wt(tt,l); y=np.zeros(len(x)-t0)
        for k in np.where(A>0)[0]: y+=A[k]*np.exp(-D[k]*tt)*np.cos(2*np.pi*F[k]*(tt+w[k]*WW)+P[k])
        return np.r_[np.zeros(t0),y]
    out=[]
    for lo,hi in BANDS:
        sel=use&(F>=lo)&(F<hi)
        if sel.sum()==0: continue
        target=band_t60(x,lo,hi,t0,n_end)
        if not np.isfinite(target) or target<=0: continue
        for it in range(4):
            cur=band_t60(model(A,P,D),lo,hi,t0,n_end)
            if not np.isfinite(cur) or cur<=0 or 0.85<cur/target<1.18: break
            Dk,Ak,Pk=D.copy(),A.copy(),P.copy(); D[sel]*=np.clip(cur/target,0.33,3); A,P=solve(D)
            if A.max()>1.6: D,A,P=Dk,Ak,Pk; break
        out.append('%d-%d %.2f/%.2f'%(lo,hi,cur,target))
    l.update(decay=D.tolist(),amp=A.tolist(),phase=P.tolist())
    rep.append(f'v{i+1}: '+' '.join(out)+f'  maxA {A.max():.2f}')
m['fix']=m.get('fix','')+' + HF band decay match'
json.dump(m,open(path,'w')); print(d); print('\n'.join(rep))
