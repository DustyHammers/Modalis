"""Build one modal model per drum from its 7 analysed velocity layers.
Shared mode *slots* (clusters across layers); each layer keeps its own exact f,d,A,phase per slot."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from modal import *
from pipeline import band_env_model, synth_warped, aweight as _aw
# Tom redo (2026-12-20): the weighting flat below 500 Hz, so the low partials that ring longest (a floor tom's
# second and third modes at 90-100 Hz) are not dropped against the A-weighting's -20 dB there
def aweight(f):
    f=np.asarray(f,float); return np.maximum(_aw(f),_aw(np.full_like(f,500.0)))*(f>=0)
K=int(os.environ.get('K',96))
def cluster(Ms, tol_rel=0.006, tol_abs=0.8):
    pts=np.concatenate([np.c_[M[:,:3],np.full(len(M),i)] for i,M in enumerate(Ms)])
    pts=pts[np.argsort(pts[:,0])]
    groups=[]; cur=[pts[0]]
    for p in pts[1:]:
        if p[0]-cur[-1][0] < max(tol_abs,tol_rel*p[0]): cur.append(p)
        else: groups.append(np.array(cur)); cur=[p]
    groups.append(np.array(cur)); return groups
def robust_glide(J):
    g=np.array([min(max(j['glide_g'],0),0.8) for j in J]); tau=np.array([j['glide_tau'] for j in J])
    for i in range(1,7): g[i]=min(g[i],g[i-1])
    ok=g>0.05
    t=float(np.median(tau[ok])) if ok.any() else 0.05
    return g, t
def build(drum):
    J=[json.load(open(f'ana/{drum}_v{v}.json')) for v in range(1,8)]
    Ms=[np.array(j['modes_all']) for j in J]
    # keep each layer's 128 strongest (weighted) modes as candidates
    for i,M in enumerate(Ms):
        E=M[:,2]**2/(4*np.maximum(M[:,1],0.5))*aweight(M[:,0])**2
        Ms[i]=M[np.sort(np.argsort(E)[::-1][:128])]
    G=cluster(Ms)
    sc=[]
    for g in G:
        E=g[:,2]**2/(4*np.maximum(g[:,1],0.5))*aweight(g[:,0])**2
        sc.append(np.sqrt(E).sum())          # rewards presence across many layers
    idx=np.argsort(sc)[::-1][:K]; G=[G[i] for i in idx]
    G=sorted(G,key=lambda g: np.median(g[:,0]))
    gl,tau=robust_glide(J)
    snare=drum.startswith('SNRE')
    layers=[]
    for v,j in enumerate(J,1):
        F=[];D=[]
        for g in G:
            mem=g[g[:,3]==v-1]
            if len(mem): k=np.argmax(mem[:,2]**2/np.maximum(mem[:,1],.5)); F.append(mem[k,0]); D.append(mem[k,1])
            else: F.append(np.median(g[:,0])); D.append(np.median(g[:,1]))
        F=np.array(F); D=np.array(D)
        x,_=sf.read(f"wav/{drum}_v{v}.wav"); t0=j['t0']; gg=j['glide_g']; tt=j['glide_tau']
        xu=np.r_[np.zeros(t0),dewarp(x,t0,gg,tt)] if gg>0 else x
        start=t0+int(0.003*SR); n=min(len(xu)-start,int(1.5*SR))
        A,ph=ls_amps(xu[start:],F,D,n); dt=(start-t0)/SR
        A=A*np.exp(D*dt); ph=ph-2*np.pi*F*dt
        M=np.c_[F,D,A,ph]
        y=synth_warped(M,len(x),t0,gg,tt); r=x-y
        nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
        cap=1.0 if snare else 0.35          # noise layer is a transient/wire layer, never a drone
        for b in nb: b['decay']=max(b['decay'],6.91/cap)
        L=int(0.020*SR); fade=int(0.005*SR)
        click=r[t0:t0+L].copy(); click[-fade:]*=np.linspace(1,0,fade)
        snr=10*np.log10(np.sum(x**2)/np.sum(r**2))
        layers.append(dict(v=v,freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=ph.tolist(),glide_g=float(gl[v-1]),glide_tau=float(j['glide_tau'] if (gl[v-1]>0.05 and 0.01<j['glide_tau']<0.4) else tau),
                           noise=nb,click=click.astype(np.float32).tolist(),snr=float(snr),len=len(x)))
    return dict(drum=drum,K=len(G),glide_tau=tau,layers=layers,f0=J[-1]['f0'])
if __name__=='__main__':
    os.makedirs('models',exist_ok=True)
    for drum in sys.argv[1:]:
        m=build(drum); json.dump(m,open(f'models/{drum}.json','w'))
        print(drum,'K=%d tau=%.3f'%(m['K'],m['glide_tau']),'snr',[round(l['snr'],1) for l in m['layers']],'glide',[round(l['glide_g'],2) for l in m['layers']],flush=True)
