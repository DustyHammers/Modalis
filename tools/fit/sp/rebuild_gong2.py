"""Rebuild the gong drum model with a two-stage tension-modulation glide."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model, aweight
from build_models import cluster
from fix_models2 import t60
from engine import ModalDrum
d='TOM_735_SPgongtom1_DRY7S'; FM=44.0
def synth2(M,n,t0,G):
    yu=synth(M,n,t0); return np.r_[np.zeros(t0),rewarp2(yu[t0:],n-t0,G)]
X=[];T0=[];GL=[];XU=[];MS=[]
for v in range(1,8):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); t0=onset(x)
    fi,g1,t1,g2,t2=glide_fit2(x,t0,FM)
    G=[(g1,t1),(g2,t2)]
    xu=np.r_[np.zeros(t0),dewarp2(x,t0,G)]
    _,M=analyze(xu,maxdur=2.5)
    X.append(x);T0.append(t0);GL.append(G);XU.append(xu);MS.append(M)
    print(f'v{v} f_inf {fi:.2f}  glide {g1:.2f}/{t1:.3f}s + {g2:.3f}/{t2:.2f}s  modes {len(M)}',flush=True)
# softer hits never glide more than harder ones (both stages)
for s in (0,1):
    for i in range(1,7):
        g=min(GL[i][s][0],GL[i-1][s][0]); GL[i][s]=(g,GL[i][s][1])
# shared slots
Ms=[]
for M in MS:
    E=M[:,2]**2/(4*np.maximum(M[:,1],0.5))*aweight(M[:,0])**2; Ms.append(M[np.sort(np.argsort(E)[::-1][:128])])
Gc=cluster(Ms); sc=[np.sqrt((g[:,2]**2/(4*np.maximum(g[:,1],.5))*aweight(g[:,0])**2)).sum() for g in Gc]
Gc=[Gc[i] for i in np.argsort(sc)[::-1][:96]]; Gc=sorted(Gc,key=lambda g:np.median(g[:,0]))
old=json.load(open('models_v2_gong_backup.json')); layers=[]
for v in range(1,8):
    i=v-1; x,t0,G,xu=X[i],T0[i],GL[i],XU[i]
    F=[];D=[]
    for g in Gc:
        mem=g[g[:,3]==i]
        if len(mem): k=np.argmax(mem[:,2]**2/np.maximum(mem[:,1],.5)); F.append(mem[k,0]); D.append(mem[k,1])
        else: F.append(np.median(g[:,0])); D.append(np.median(g[:,1]))
    F=np.array(F); D=np.array(D); use=np.ones(len(F),bool)
    # merge near-collinear slots anywhere (< 1.5 Hz apart) -> keep the strongest
    n_end=len(xu)-int(0.12*SR); start=t0+int(0.003*SR); n=min(n_end-start,int(3.0*SR))
    def solve(F,D,use):
        A=np.zeros(len(F)); ph=np.zeros(len(F)); a_,p_=ls_amps(xu[start:],F[use],D[use],n); dt=(start-t0)/SR
        A[use]=a_*np.exp(D[use]*dt); ph[use]=p_-2*np.pi*F[use]*dt; return A,ph
    A,ph=solve(F,D,use)
    for k in np.argsort(-A):
        if not use[k]: continue
        for q in np.where(use)[0]:
            if q!=k and abs(F[q]-F[k])<1.5 and A[q]<=A[k]: use[q]=False
    A,ph=solve(F,D,use)
    layers.append(dict(F=F,D=D,use=use,A=A,ph=ph))
def write_model():
    out=dict(drum=d,K=len(Gc),glide_tau=float(np.median([GL[i][0][1] for i in range(7)])),f0=41.5,fix='v3: two-stage glide rebuild',layers=[])
    for i,l in enumerate(layers):
        x,t0,G=X[i],T0[i],GL[i]
        M=np.c_[l['F'],l['D'],l['A'],l['ph']]; y=synth2(M,len(x),t0,G); r=x-y
        nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
        for b in nb: b['decay']=max(b['decay'],6.91/0.35)
        Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        out['layers'].append(dict(v=i+1,freq=l['F'].tolist(),decay=l['D'].tolist(),amp=l['A'].tolist(),phase=l['ph'].tolist(),
            glide_g=float(G[0][0]),glide_tau=float(G[0][1]),glide_g2=float(G[1][0]),glide_tau2=float(G[1][1]),
            noise=nb,click=click.astype(np.float32).tolist(),snr=float(10*np.log10(np.sum(x**2)/np.sum(r**2))),len=len(x)))
    json.dump(out,open(f'models/{d}.json','w'))
write_model()
# fundamental decay match (same method as fix v2), on the rest frequency
fm=41.5
for i,l in enumerate(layers):
    x,t0=X[i],T0[i]; target=t60(x[t0:len(x)-int(0.12*SR)],FM)
    def eng():
        e=ModalDrum(f'models/{d}.json',vel_range_db=0); e.strike(1-i/6); return t60(e.render(len(x)-t0+2*SR),FM)
    cur=eng(); before=cur
    if np.isfinite(target) and not (0.85<cur/target<1.15):
        cl=np.where((np.abs(np.log(l['F']/fm))<np.log(1.12))&l['use'])[0]; dd=6.91/target
        for it in range(4):
            l['D'][cl]=dd
            n_end=len(XU[i])-int(0.12*SR); start=t0+int(0.003*SR); n=min(n_end-start,int(3.0*SR))
            A=np.zeros(len(l['F'])); ph=np.zeros(len(l['F'])); u=l['use']
            a_,p_=ls_amps(XU[i][start:],l['F'][u],l['D'][u],n); dt=(start-t0)/SR
            A[u]=a_*np.exp(l['D'][u]*dt); ph[u]=p_-2*np.pi*l['F'][u]*dt; l['A']=A; l['ph']=ph
            write_model(); cur=eng()
            if not np.isfinite(cur) or 0.9<cur/target<1.1: break
            dd*=cur/target
    print(f'v{i+1} fundamental T60 {before:.1f} -> {cur:.1f}  (orig {target:.1f})  maxA {l["A"].max():.2f}',flush=True)
