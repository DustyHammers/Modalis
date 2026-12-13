"""Model for RIM_723 SPsnare2 shot DRY4S (4 layers). No glide (fundamental steady within ~1 %).
Same structure as the drum models: shared mode slots across layers, per-layer f/d/A/phase, noise bands, 20 ms click."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model, aweight
from build_models import cluster
name=sys.argv[1]; NL=int(sys.argv[2]); K=96
X=[];T0=[];MS=[]
for v in range(1,NL+1):
    x,_=sf.read(f'wav/{name}_v{v}.wav'); t0=onset(x); _,M=analyze(x,maxdur=1.5)
    X.append(x);T0.append(t0);MS.append(M); print(f'v{v}: {len(M)} modes',flush=True)
Ms=[M[np.sort(np.argsort(M[:,2]**2/(4*np.maximum(M[:,1],.5))*aweight(M[:,0])**2)[::-1][:128])] for M in MS]
G=cluster(Ms); sc=[np.sqrt((g[:,2]**2/(4*np.maximum(g[:,1],.5))*aweight(g[:,0])**2)).sum() for g in G]
G=[G[i] for i in np.argsort(sc)[::-1][:K]]; G=sorted(G,key=lambda g:np.median(g[:,0]))
layers=[]
for v in range(1,NL+1):
    i=v-1; x,t0=X[i],T0[i]
    F=[];D=[]
    for g in G:
        mem=g[g[:,3]==i]
        if len(mem): k=np.argmax(mem[:,2]**2/np.maximum(mem[:,1],.5)); F.append(mem[k,0]); D.append(mem[k,1])
        else: F.append(np.median(g[:,0])); D.append(np.median(g[:,1]))
    F=np.array(F); D=np.array(D); use=np.ones(len(F),bool)
    start=t0+int(0.003*SR); n_end=len(x)-int(0.12*SR); n=min(n_end-start,int(1.5*SR)); t=np.arange(n)/SR+(start-t0)/SR
    def solve(use):
        B=np.empty((n,2*use.sum())); idx=np.where(use)[0]
        for j,k in enumerate(idx): e=np.exp(-D[k]*t); B[:,2*j]=e*np.cos(2*np.pi*F[k]*t); B[:,2*j+1]=e*np.sin(2*np.pi*F[k]*t)
        lam=1e-4*np.mean(np.sum(B*B,0)); c=np.linalg.solve(B.T@B+lam*np.eye(B.shape[1]),B.T@x[start:start+n])
        A=np.zeros(len(F)); P=np.zeros(len(F)); A[idx]=np.hypot(c[0::2],c[1::2]); P[idx]=np.arctan2(-c[1::2],c[0::2]); return A,P
    A,P=solve(use)
    for k in np.argsort(-A):
        if not use[k]: continue
        for q in np.where(use)[0]:
            if q!=k and abs(F[q]-F[k])<1.0 and A[q]<=A[k]: use[q]=False
    A,P=solve(use)
    y=synth(np.c_[F,D,A,P],len(x),t0); r=x-y
    nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
    for b in nb: b['decay']=max(b['decay'],6.91/1.0)          # snare-type noise cap (wires), as for the snares
    Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
    snr=10*np.log10(np.sum(x**2)/np.sum(r**2))
    layers.append(dict(v=v,freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist(),glide_g=0.0,glide_tau=0.05,
                       noise=nb,click=click.astype(np.float32).tolist(),snr=float(snr),len=len(x)))
    print(f'v{v} SNR {snr:.1f} dB  maxA {A.max():.2f}  slots {use.sum()}',flush=True)
json.dump(dict(drum=name,K=len(G),glide_tau=0.05,f0=float(sys.argv[3]),layers=layers,fix='rim shot model, no glide'),open(f'models/{name}.json','w'))
print('written')
