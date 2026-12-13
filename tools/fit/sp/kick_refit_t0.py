"""Kick refit: solve slot amplitudes from the very first sample (no 3 ms skip, so nothing is extrapolated back
to the onset), keeping the current f/d/glide; then recompute noise bands and the 20 ms click from the new residual."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model
def Wt(t,l): return sum(g*ta*(1-np.exp(-t/ta)) for g,ta in ((l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))) if g>0)
WEIGHT=float(__import__('os').environ.get('W0','12'))
for d in sys.argv[1:]:
    path=f'models/{d}.json'; m=json.load(open(path)); rep=[]
    for i,l in enumerate(m['layers']):
        x,_=sf.read(f'wav/{d}_v{i+1}.wav'); t0=onset(x); n_end=len(x)-int(0.12*SR)
        F=np.array(l['freq']); D=np.array(l['decay']); w=np.array(l.get('glide_w',np.ones(len(F)))); use=np.array(l['amp'])>0
        n=min(n_end-t0,int(3.0*SR)); t=np.arange(n)/SR; W=Wt(t,l); idx=np.where(use)[0]
        B=np.empty((n,2*len(idx)))
        for j,k in enumerate(idx):
            ph=2*np.pi*F[k]*(t+w[k]*W); e=np.exp(-D[k]*t); B[:,2*j]=e*np.cos(ph); B[:,2*j+1]=e*np.sin(ph)
        wts=np.ones(n); wts[:int(0.010*SR)]=WEIGHT          # weight the first 10 ms so the bank can't hide a burst for the click to cancel
        Bw=B*wts[:,None]; lam=1e-4*np.mean(np.sum(Bw*Bw,0)); c=np.linalg.solve(Bw.T@Bw+lam*np.eye(B.shape[1]),Bw.T@(x[t0:t0+n]*wts))
        A=np.zeros(len(F)); P=np.zeros(len(F)); A[idx]=np.hypot(c[0::2],c[1::2]); P[idx]=np.arctan2(-c[1::2],c[0::2])
        # stage 2: high slots (>= 250 Hz) re-fitted against the original's own >250 Hz content (minus the low slots),
        # so their level is set by the original HF, not left as a tiny remainder of a body-dominated fit
        hi_k=[k for k in idx if F[k]>=250]; lo_k=[k for k in idx if F[k]<250]
        if hi_k:
            ylo=np.zeros(n)
            for k in lo_k: ylo+=A[k]*np.exp(-D[k]*t)*np.cos(2*np.pi*F[k]*(t+w[k]*W)+P[k])
            tgt=sosfiltfilt(butter(4,250,'high',fs=SR,output='sos'),x[t0:t0+n]-ylo)
            Bh=np.empty((n,2*len(hi_k)))
            for j,k in enumerate(hi_k):
                ph=2*np.pi*F[k]*(t+w[k]*W); e=np.exp(-D[k]*t); Bh[:,2*j]=e*np.cos(ph); Bh[:,2*j+1]=e*np.sin(ph)
            Bw=Bh*wts[:,None]; lam=1e-3*np.mean(np.sum(Bw*Bw,0)); ch=np.linalg.solve(Bw.T@Bw+lam*np.eye(Bh.shape[1]),Bw.T@(tgt*wts))
            for j,k in enumerate(hi_k): A[k]=np.hypot(ch[2*j],ch[2*j+1]); P[k]=np.arctan2(-ch[2*j+1],ch[2*j])
        tt=np.arange(len(x)-t0)/SR; WW=Wt(tt,l)
        def synth_k(ks):
            yy=np.zeros(len(x)-t0)
            for k in ks: yy+=A[k]*np.exp(-D[k]*tt)*np.cos(2*np.pi*F[k]*(tt+w[k]*WW)+P[k])
            return yy
        # stage 3: per-band level match of the bank against the original, 10-100 ms (where soft layers went wrong)
        xs=x[t0:]
        for it in range(3):
            yy=synth_k(idx)
            for lo_,hi_ in ((250,500),(500,1000),(1000,2000),(2000,4000),(4000,9000)):
                sel=[k for k in idx if lo_<=F[k]<hi_]
                if not sel: continue
                bp=lambda s: sosfiltfilt(butter(3,[lo_,hi_],'band',fs=SR,output='sos'),s)[int(0.010*SR):int(0.100*SR)]
                ro=np.sqrt(np.mean(bp(xs)**2))+1e-9; rm=np.sqrt(np.mean(bp(yy)**2))+1e-9
                if rm>1.12*ro:
                    for k in sel: A[k]*=max(ro/rm,0.03)
        y=np.r_[np.zeros(t0),synth_k(idx)]; r=x-y
        # noise layer models only what is left AFTER the 20 ms click window (the click already carries the attack)
        rn=r.copy(); fz=int(0.020*SR); rn[t0:t0+fz]*=np.linspace(0,1,fz)**2
        nb=[b for b in band_env_model(rn,t0) if b['lo']>=180]
        for b in nb: b['decay']=max(b['decay'],6.91/0.35)
        Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        l.update(amp=A.tolist(),phase=P.tolist(),noise=nb,click=click.astype(np.float32).tolist(),snr=float(10*np.log10(np.sum(x**2)/np.sum(r**2))))
        hp=lambda s: sosfiltfilt(butter(3,300,'high',fs=SR,output='sos'),s)
        hx,hy=hp(x[t0:t0+int(.03*SR)]),hp(y[t0:t0+int(.03*SR)])
        rep.append('v%d maxA %.2f HF0-3ms model/orig %.3f/%.3f click pk %.3f'%(i+1,A.max(),np.sqrt(np.mean(hy[:132]**2)),np.sqrt(np.mean(hx[:132]**2)),np.abs(click).max()))
    m['fix']=m.get('fix','')+' + amplitudes solved from onset (no pre-onset extrapolation), click/noise recomputed'
    json.dump(m,open(path,'w')); print(d); print('\n'.join(rep))
