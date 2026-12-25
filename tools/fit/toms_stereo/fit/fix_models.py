"""Model fix v2 (2026-11-23): robust glide per layer + direct refit of the main-mode (fundamental) cluster.
- glide: refit where the original fit hit its bounds (tau < 20 ms or g > 0.8); window starts 30 ms after onset.
  The SAME (g, tau) is now used for dewarping in analysis and for the engine (previously they could differ).
- main cluster (slots within +-10 % of the main mode): replaced by ESPRIT poles fitted on a narrow band around the
  main mode over the whole usable sample (onset+20 ms .. end-120 ms, before the ddrum fade), so long decays and
  beating doublets come from the late tail, not the attack.
- all slot amplitudes are then re-solved by least squares; noise bands and click recomputed from the new residual."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from modal import *
from pipeline import band_env_model, synth_warped
from scipy.optimize import least_squares
def glide_fit_robust(x,t0,f0):
    sos=butter(3,[f0*0.7,f0*1.6],'band',fs=SR,output='sos'); y=sosfiltfilt(sos,x[t0:])
    a=hilbert(y); env=np.abs(a); inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi),int(SR/f0))
    t=np.arange(len(inst))/SR; i0=int(0.03*SR); i1=min(len(inst)-int(0.12*SR),int(0.8*SR))
    env_db=20*np.log10(env[:len(inst)]/env.max()+1e-12); w=(env_db[i0:i1]>-40).astype(float)
    tt=t[i0:i1]; ff=inst[i0:i1]
    r=least_squares(lambda p: w*(p[0]*(1+p[1]*np.exp(-tt/p[2]))-ff),[f0,0.2,0.08],bounds=([f0*0.8,0.0,0.02],[f0*1.2,0.8,0.5]))
    return r.x
def narrow_poles(xu,t0,fm,n_end):
    bw=max(0.10*fm,8.0); dec=max(1,int(SR/(6*bw)))
    seg=xu[t0:n_end]; n=np.arange(len(seg))
    h=firwin(int(3*SR/bw)|1,bw/(SR/2))
    z=fftconvolve(seg*np.exp(-2j*np.pi*fm*n/SR),h,'same')
    i0=max(int(0.02*SR),len(h)//2); zd=z[i0:len(z)-len(h)//2:dec]
    if len(zd)<60: return []
    p=esprit(zd,L=min(len(zd)//2,300),thr_db=-40,maxorder=4); fsd=SR/dec; out=[]
    for q in p:
        f=fm+np.angle(q)*fsd/(2*np.pi); d=-np.log(abs(q))*fsd
        if abs(np.log(f/fm))<np.log(1.10) and 0.05<d<60: out.append((f,d))
    return out
def fix(drum):
    m=json.load(open(f'models/{drum}.json')); L=m['layers']; nl=len(L)
    # main mode from middle layer (same rule as the engine)
    mid=nl//2; F=np.array(L[mid]['freq']); E=np.array(L[mid]['amp'])**2/np.maximum(np.array(L[mid]['decay']),.5)
    low=F<600; fm_ref=F[low][np.argmax(E[low])]
    # 1. robust glide
    G=[];T=[];X=[];T0=[]
    for v in range(1,nl+1):
        x,_=sf.read(f'wav/{drum}_v{v}.wav'); j=json.load(open(f'ana/{drum}_v{v}.json')); t0=j['t0']
        g,tau=j['glide_g'],j['glide_tau']
        if g>0.8 or tau<0.02 or g<0: _,g,tau=glide_fit_robust(x,t0,fm_ref)
        if g<0.015: g=0.0
        G.append(g);T.append(tau);X.append(x);T0.append(t0)
    G=np.array(G); 
    for i in range(1,nl): G[i]=min(G[i],G[i-1])         # softer hits never glide more than harder ones
    ok=G>0.05; tmed=float(np.median(np.array(T)[ok])) if ok.any() else 0.05
    T=[t if (G[i]>0.05 and 0.02<=t<0.4) else tmed for i,t in enumerate(T)]
    m['glide_tau']=tmed
    rep=[]
    for i,l in enumerate(L):
        x,t0,g,tau=X[i],T0[i],G[i],T[i]
        xu=np.r_[np.zeros(t0),dewarp(x,t0,g,tau)] if g>0 else x
        n_end=len(xu)-int(0.12*SR)
        F=np.array(l['freq']); D=np.array(l['decay'])
        cl=np.where(np.abs(np.log(F/fm_ref))<np.log(1.10))[0]
        P=narrow_poles(xu,t0,fm_ref,n_end)
        P=sorted(P,key=lambda p:p[1])[:len(cl)]            # keep the slowest (they carry the ring) up to the slot count
        use=np.ones(len(F),bool)
        if not P: cl=[]                                    # nothing reliable found: keep the original cluster slots
        for k,ci in enumerate(cl):
            if k<len(P): F[ci],D[ci]=P[k]
            else: use[ci]=False                            # surplus cluster slots silenced
        start=t0+int(0.003*SR); n=min(n_end-start,int(3.0*SR))
        A=np.zeros(len(F)); ph=np.zeros(len(F))
        a_,p_=ls_amps(xu[start:],F[use],D[use],n); dt=(start-t0)/SR
        A[use]=a_*np.exp(D[use]*dt); ph[use]=p_-2*np.pi*F[use]*dt
        M=np.c_[F,D,A,ph]; y=synth_warped(M,len(x),t0,g,tau); r=x-y
        nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
        cap=1.0 if drum.startswith('SNRE') else 0.35
        for b in nb: b['decay']=max(b['decay'],6.91/cap)
        Lc=int(0.020*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=ph.tolist(),glide_g=float(g),glide_tau=float(tau),
                 noise=nb,click=click.astype(np.float32).tolist(),snr=float(10*np.log10(np.sum(x**2)/np.sum(r**2))))
        rep.append('%d poles T60 %s'%(len(P),'/'.join('%.1f'%(6.91/p[1]) for p in P)))
    m['fix']='v2 main-cluster refit + robust glide'
    json.dump(m,open(f'models/{drum}.json','w'))
    print(drum,'glide',np.round(G,2).tolist(),'| main cluster:',' ; '.join(rep[:3]),'...',flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: fix(d)
