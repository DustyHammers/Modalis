"""Model fix v2 (2026-11-23): robust glide + fundamental decay matched to the original.
1. glide refit where the first fit hit its bounds (gong v5-v7 had g~1.3-1.5, tau~10 ms = attack artefacts).
   The same (g, tau) is used for dewarping and by the engine.
2. main-mode cluster (+-10 % of the main mode): slots closer than 1 Hz merged; cluster decay set from the measured
   ring time of the original's fundamental band, then corrected by re-rendering through the engine (2 passes).
   Only applied where engine and original differ by more than 25 %.
3. amplitudes re-solved by least squares; noise bands and click recomputed."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from modal import *
from pipeline import band_env_model, synth_warped
from fix_models import glide_fit_robust
from engine import ModalDrum
def t60(y,f0):
    sos=butter(3,[f0*0.85,f0*1.18],'band',fs=SR,output='sos'); e=np.abs(hilbert(sosfiltfilt(sos,y)))
    db=20*np.log10(e/e.max()+1e-12); i0=max(int(np.argmax(e)),int(0.15*SR))
    i1=i0+np.argmax(db[i0:]<db[i0]-30) if np.any(db[i0:]<db[i0]-30) else len(db)-int(0.05*SR)
    if i1-i0<2000: return np.nan
    return -60/np.polyfit(np.arange(i0,i1)/SR,db[i0:i1],1)[0]
def solve_layer(x,t0,g,tau,F,D,use,drum):
    xu=np.r_[np.zeros(t0),dewarp(x,t0,g,tau)] if g>0 else x
    n_end=len(xu)-int(0.12*SR); start=t0+int(0.003*SR); n=min(n_end-start,int(3.0*SR))
    A=np.zeros(len(F)); ph=np.zeros(len(F))
    a_,p_=ls_amps(xu[start:],F[use],D[use],n); dt=(start-t0)/SR
    A[use]=a_*np.exp(D[use]*dt); ph[use]=p_-2*np.pi*F[use]*dt
    y=synth_warped(np.c_[F,D,A,ph],len(x),t0,g,tau); r=x-y
    nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
    cap=1.0 if drum.startswith('SNRE') else 0.35
    for b in nb: b['decay']=max(b['decay'],6.91/cap)
    Lc=int(0.020*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
    return A,ph,nb,click,float(10*np.log10(np.sum(x**2)/np.sum(r**2)))
def engine_t60(path,v,nl,f,n):
    m=ModalDrum(path,vel_range_db=0); m.strike(1-(v-1)/(nl-1)); return t60(m.render(n),f)
def fix(drum):
    path=f'models/{drum}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L)
    mid=nl//2; F=np.array(L[mid]['freq']); E=np.array(L[mid]['amp'])**2/np.maximum(np.array(L[mid]['decay']),.5)
    low=F<600; fm=F[low][np.argmax(E[low])]
    G=[];T=[];X=[];T0=[]
    for v in range(1,nl+1):
        x,_=sf.read(f'wav/{drum}_v{v}.wav'); j=json.load(open(f'ana/{drum}_v{v}.json')); t0=j['t0']
        g,tau=j['glide_g'],j['glide_tau']
        if g>0.8 or tau<0.02 or g<0: _,g,tau=glide_fit_robust(x,t0,fm)
        if g<0.015: g=0.0
        G.append(g);T.append(tau);X.append(x);T0.append(t0)
    G=np.array(G)
    for i in range(1,nl): G[i]=min(G[i],G[i-1])
    ok=G>0.05; tmed=float(np.median(np.array(T)[ok])) if ok.any() else 0.05
    T=[t if (G[i]>0.05 and 0.02<=t<0.4) else tmed for i,t in enumerate(T)]
    m['glide_tau']=tmed
    glide_changed=any(abs(G[i]-L[i]['glide_g'])>1e-6 for i in range(nl))
    report=[]
    for i,l in enumerate(L):
        x,t0,g,tau=X[i],T0[i],float(G[i]),float(T[i]); v=i+1
        F=np.array(l['freq']); D=np.array(l['decay']); use=np.array(l['amp'])>0
        target=t60(x[t0:len(x)-int(0.12*SR)],fm)
        l.update(glide_g=g,glide_tau=tau)
        if glide_changed:   # refit amplitudes with the corrected dewarp first
            A,ph,nb,click,snr=solve_layer(x,t0,g,tau,F,D,use,drum); l.update(amp=A.tolist(),phase=ph.tolist(),noise=nb,click=click.tolist(),snr=snr)
        json.dump(m,open(path,'w'))
        n=len(x)-t0+int(2*SR); cur=engine_t60(path,v,nl,fm,n)
        before=cur
        if np.isfinite(target) and np.isfinite(cur) and not (0.8<cur/target<1.25):
            cl=np.where(np.abs(np.log(F/fm))<np.log(1.10))[0]
            # merge slots closer than 1 Hz (near-collinear pairs make LS blow up / cancel)
            keep=[]
            for c in cl[np.argsort(-np.array(l['amp'])[cl])]:
                if all(abs(F[c]-F[k])>=1.0 for k in keep): keep.append(c)
                else: use[c]=False
            d=6.91/target
            for it in range(3):
                D[keep]=d
                A,ph,nb,click,snr=solve_layer(x,t0,g,tau,F,D,use,drum)
                l.update(decay=D.tolist(),amp=A.tolist(),phase=ph.tolist(),noise=nb,click=click.tolist(),snr=snr)
                json.dump(m,open(path,'w'))
                cur=engine_t60(path,v,nl,fm,n)
                if not np.isfinite(cur) or 0.9<cur/target<1.1: break
                d*=cur/target
        report.append('v%d %.1f->%.1f (orig %.1f)'%(v,before,cur,target))
    m['fix']='v2: robust glide + fundamental decay matched to original'
    json.dump(m,open(path,'w'))
    print(drum,'glide',np.round(G,2).tolist(),'|',' '.join(report),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: fix(d)
