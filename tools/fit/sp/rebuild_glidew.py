"""Gong rebuild v4: only the fundamental and the ~88 Hz partial glide (measured); upper partials are stationary.
Each slot carries a glide weight w (1 below 2.4*f_inf, fading to 0 at 2.9*f_inf). Low modes are found in the
two-stage dewarped domain, upper modes in the original domain; amplitudes are solved in the original time domain
with exactly the engine's phase model  phi = 2*pi*f*(t + w*W(t)),  W(t)=sum g*tau*(1-exp(-t/tau))."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model, aweight
from build_models import cluster
from fix_models2 import t60
d=sys.argv[1]; prev=json.load(open(f'models_kick_v2_backup/{d}.json'))
FI=float(sys.argv[2]); LO_W=1.5*FI; HI_W=1.9*FI
def wfun(f): return np.clip((HI_W-f)/(HI_W-LO_W),0,1)
def Wt(t,l): return sum(g*ta*(1-np.exp(-t/ta)) for g,ta in ((l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))) if g>0)
def basis(F,D,w,t,W):
    B=np.empty((len(t),2*len(F)))
    for k in range(len(F)):
        ph=2*np.pi*F[k]*(t+w[k]*W); e=np.exp(-D[k]*t); B[:,2*k]=e*np.cos(ph); B[:,2*k+1]=e*np.sin(ph)
    return B
def synthw(F,D,A,P,w,n,l):
    t=np.arange(n)/SR; W=Wt(t,l); y=np.zeros(n)
    for k in range(len(F)):
        if A[k]: y+=A[k]*np.exp(-D[k]*t)*np.cos(2*np.pi*F[k]*(t+w[k]*W)+P[k])
    return y
# ---------- candidates
import os
X=[];T0=[];CAND=[]
cache=f'{d}_cand.npz'; C=dict(np.load(cache,allow_pickle=True)) if os.path.exists(cache) else {}
for v in range(1,8):
    l=prev['layers'][v-1]; x,_=sf.read(f'wav/{d}_v{v}.wav'); t0=onset(x)
    G=[(l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))]
    xu=np.r_[np.zeros(t0),dewarp2(x,t0,G)]
    if f'v{v}' in C: M=C[f'v{v}']
    else:
        _,Mlo=analyze(xu,maxdur=2.5); Mlo=Mlo[Mlo[:,0]<HI_W]
        _,Mhi=analyze(x,skip_ms=3.0,maxdur=2.5); Mhi=Mhi[Mhi[:,0]>=LO_W*1.05]
        M=np.r_[Mlo,Mhi]; C[f'v{v}']=M; np.savez(cache,**C)
    X.append(x); T0.append(t0); CAND.append(M)
Ms=[]
for M in CAND:
    E=M[:,2]**2/(4*np.maximum(M[:,1],0.5))*aweight(M[:,0])**2; Ms.append(M[np.sort(np.argsort(E)[::-1][:128])])
Gc=cluster(Ms); sc=[np.sqrt((g[:,2]**2/(4*np.maximum(g[:,1],.5))*aweight(g[:,0])**2)).sum() for g in Gc]
Gc=[Gc[i] for i in np.argsort(sc)[::-1][:96]]; Gc=sorted(Gc,key=lambda g:np.median(g[:,0]))
out=dict(prev); out['layers']=[]; out['fix']='kick v3: glide only on the fundamental (per-mode glide weight), upper modes stationary'
for v in range(1,8):
    i=v-1; l=dict(prev['layers'][i]); x,t0=X[i],T0[i]
    F=[];D=[]
    for g in Gc:
        mem=g[g[:,3]==i]
        if len(mem): k=np.argmax(mem[:,2]**2/np.maximum(mem[:,1],.5)); F.append(mem[k,0]); D.append(mem[k,1])
        else: F.append(np.median(g[:,0])); D.append(np.median(g[:,1]))
    F=np.array(F); D=np.array(D); w=wfun(F); use=np.ones(len(F),bool)
    start=t0+int(0.003*SR); n_end=len(x)-int(0.12*SR); n=min(n_end-start,int(3.0*SR))
    t=np.arange(n)/SR+(start-t0)/SR; W=Wt(t,l)
    def solve(D,use):
        B=basis(F[use],D[use],w[use],t,W); lam=1e-4*np.mean(np.sum(B*B,0))
        c=np.linalg.solve(B.T@B+lam*np.eye(B.shape[1]),B.T@x[start:start+n])
        A=np.zeros(len(F)); P=np.zeros(len(F)); A[use]=np.hypot(c[0::2],c[1::2]); P[use]=np.arctan2(-c[1::2],c[0::2]); return A,P
    A,P=solve(D,use)
    for k in np.argsort(-A):                      # drop near-collinear neighbours (< 1.5 Hz)
        if not use[k]: continue
        for q in np.where(use)[0]:
            if q!=k and abs(F[q]-F[k])<1.5 and A[q]<=A[k]: use[q]=False
    A,P=solve(D,use)
    # ---- decay matching: main cluster, then strongest partial clusters 60-450 Hz (measured on the original)
    def bt60(y,f,bw=0.05):
        sos=butter(2,[f*(1-bw),f*(1+bw)],'band',fs=SR,output='sos'); e=np.abs(hilbert(sosfiltfilt(sos,y[t0:n_end]))); db=20*np.log10(e/e.max()+1e-12)
        i0=max(int(np.argmax(e)),int(0.25*SR)); seg=db[i0:]; i1=i0+(np.argmax(seg<seg[0]-25) if np.any(seg<seg[0]-25) else len(seg)-1)
        return -60/np.polyfit(np.arange(i0,i1)/SR,db[i0:i1],1)[0] if i1-i0>3000 else np.nan
    def model_sig(A,P,D): return np.r_[np.zeros(t0),synthw(F,D,A,P,w,len(x)-t0,l)]
    cents=[FI]
    E=A**2/(2*np.maximum(D,.5))
    for k in np.argsort(-E):
        if use[k] and 60<F[k]<450 and all(abs(np.log(F[k]/c))>np.log(1.06) for c in cents): cents.append(F[k])
        if len(cents)==7: break
    rep=[]
    for c in cents:
        glides=wfun(c)>0
        bw=0.18 if glides else 0.05
        cl=np.where(use&(np.abs(np.log(F/c))<np.log(1.12 if glides else 1.05)))[0]
        target=bt60(x,c,bw)
        if not np.isfinite(target) or not (0.1<target<30) or len(cl)==0: continue
        for it in range(4):
            cur=bt60(model_sig(A,P,D),c,bw)
            if not np.isfinite(cur) or cur<=0 or 0.88<cur/target<1.14: break
            Dk,Ak,Pk=D.copy(),A.copy(),P.copy()
            D[cl]*=np.clip(cur/target,0.33,3); A,P=solve(D,use)
            if A.max()>1.5: D,A,P=Dk,Ak,Pk; break
        rep.append('%.0f:%.1f/%.1f'%(c,cur,target))
    y=model_sig(A,P,D); r=x-y
    nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
    for b in nb: b['decay']=max(b['decay'],6.91/0.35)
    Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
    l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist(),glide_w=w.tolist(),noise=nb,
             click=click.astype(np.float32).tolist(),snr=float(10*np.log10(np.sum(x**2)/np.sum(r**2))))
    out['layers'].append(l)
    print(f'v{v} T60 model/orig  '+' '.join(rep)+f'   maxA {A.max():.2f}  slots {use.sum()}  gliding slots {(use&(w>0)).sum()}',flush=True)
json.dump(out,open(f'models/{d}.json','w'))
print('written')
