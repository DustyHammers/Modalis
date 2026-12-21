"""Tom redo (2026-12-20): per layer a two-stage glide, f(t) = f_inf (1 + g1 e^-t/tau1 + g2 e^-t/tau2) (the engine's
glide_g2 / glide_tau2, as the gong drum), fitted robustly to the fundamental's instantaneous frequency; the slots'
amplitudes re-solved on the signal with the glide removed; then the fundamental's cluster band-fitted there
(band_refit.py's band_fit), with the SAME slots and the same number of poles in every layer, matched from the middle
layer outwards (band_refit's way), because the engine interpolates each slot's level between layers in log: a slot
silent in one layer and loud in the next would vanish at the velocities between them."""
import sys, json, itertools, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from modal import dewarp2, basis, SR
def ls_amps(x,F,D,n,alpha=1e-3):
    # ridge-regularised: close, fast-decaying slots are nearly collinear and a plain solve gives them huge amplitudes
    # that cancel each other (10" v6: 9.2 at 270 Hz, amplitudes summing to 26; with ridge 1e-3: 0.5 and 4.8, residual +0.4 %)
    B=basis(F,D,n); G=B.T@B; c=np.linalg.solve(G+alpha*np.mean(np.diag(G))*np.eye(len(G)),B.T@x[:n])
    return np.hypot(c[0::2],c[1::2]), np.arctan2(-c[1::2],c[0::2])
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.ndimage import uniform_filter1d
from scipy.optimize import least_squares
import cluster_refit as CR
def track(x,t0,fm):
    sos=butter(3,[fm*0.82,fm*1.30],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,x[t0:]))
    inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi),int(3*SR/fm)); env=20*np.log10(np.abs(a[1:])/np.abs(a).max()+1e-12)
    t=np.arange(len(inst))/SR; i0=int(0.03*SR); i1=len(inst)-int(0.15*SR)
    keep=env[i0:i1]>-45; return t[i0:i1][keep][::20], inst[i0:i1][keep][::20]
def fit(tt,ff,f_end):
    m1=lambda p: p[0]*(1+p[1]*np.exp(-tt/p[2]))
    m2=lambda p: p[0]*(1+p[1]*np.exp(-tt/p[2])+p[3]*np.exp(-tt/p[4]))
    kw=dict(loss='soft_l1',f_scale=0.5)
    r1=least_squares(lambda p: m1(p)-ff,[f_end,0.2,0.15],bounds=([f_end*0.85,0,0.05],[f_end*1.15,1.5,1.5]),**kw)
    r2=least_squares(lambda p: m2(p)-ff,[f_end*0.98,0.2,0.08,0.05,0.8],bounds=([f_end*0.85,0,0.05,0,0.3],[f_end*1.15,1.5,0.4,0.5,4.0]),**kw)
    med=lambda r: float(np.median(np.abs(r.fun)))
    c1,c2=med(r1),med(r2)
    if c2<0.8*c1: return r2.x,c1,c2
    p=r1.x; return np.r_[p,0.0,1.0],c1,c1
def run(drum):
    path=f'models/{drum}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L); rep=[]
    mid=nl//2; Fm=np.array(L[mid]['freq']); Am=np.array(L[mid]['amp']); Dm=np.array(L[mid]['decay'])
    Em=Am**2/np.maximum(Dm,0.3); low=(Fm<600)&(Am>0); fm=Fm[low][np.argmax(Em[low])]
    use=np.any([np.array(l['amp'])>0 for l in L],axis=0)
    RES=[]; XS=[]; FL=[]
    for i,l in enumerate(L):
        v=i+1; x,_=sf.read(f'wav/{drum}_v{v}.wav'); ja=json.load(open(f'ana/{drum}_v{v}.json')); t0=ja['t0']
        F=np.array(l['freq']); D=np.array(l['decay'])
        tt,ff=track(x,t0,ja['f0'])                              # around the analysis' own main mode for this layer
        p,e1,e2=fit(tt,ff,np.median(ff[-max(5,len(ff)//10):]))
        G=[(p[1],p[2]),(p[3],p[4])]
        xu=np.r_[np.zeros(t0),dewarp2(x,t0,G)]
        start=t0+int(0.003*SR); n=min(len(xu)-start-int(0.12*SR),int(3.0*SR))
        A=np.zeros(len(F)); P=np.zeros(len(F))
        a_,p_=ls_amps(xu[start:],F[use],D[use],n); dt=(start-t0)/SR
        A[use]=a_*np.exp(D[use]*dt); P[use]=p_-2*np.pi*F[use]*dt
        l.update(amp=A.tolist(),phase=P.tolist(),glide_g=float(p[1]),glide_tau=float(p[2]),glide_g2=float(p[3]),glide_tau2=float(p[4]))
        # the band fit centred on this layer's own main mode
        fl=float(p[0])                                         # the glide fit's f_inf: where this layer's main mode settles
        xs=xu[t0:]; b=min(len(xs)/SR-0.12,3.0); res=CR.band_fit(xs,fl,0.09,0.004,b)
        for r in res:   # poles closer than 2 Hz (1.5 %) beat slowly and can cancel the note: not taken
            f_=r['M'][:,0]; gap=min([abs(a-c) for j,a in enumerate(f_) for c in f_[j+1:]]+[1e9])
            if gap<max(2.0,0.015*fl): r['valid']=False
        XS.append((xu,t0)); FL.append(fl); RES.append(res); rep.append('v%d glide %.2f/%.3f + %.2f/%.2f (%.2f Hz)'%(v,p[1],p[2],p[3],p[4],e2))
    auto=[CR.pick(r)['n'] for r in RES]; N=max(n for n in range(1,4) if sum(q>=n for q in auto)>=2)   # the most poles 2+ layers find (14": a second pole at 97.5 Hz, 6 dB under the fundamental late, seen only by the soft layers' fits)
    Ms=[np.array(sorted(CR.pick(r,N)['M'].tolist(),key=lambda q:q[0])) for r in RES]
    # reference pole frequencies: the median over the layers (relative to each layer's settled pitch), not one layer's fit
    ok_n=[i for i in range(nl) if len(Ms[i])==N]
    rel=np.median([Ms[i][:,0]/FL[i] for i in ok_n],axis=0)
    good=[i for i in ok_n if np.max(np.abs(np.log(Ms[i][:,0]/(rel*FL[i]))))<np.log(1.025)]
    # the cluster's slots: N fixed slots, the strongest within 10 % of the main mode; others there silent in every layer
    E=np.mean([np.array(l['amp'])**2/np.maximum(np.array(l['decay']),0.3) for l in L],axis=0)
    cl=np.array(sorted(set(k for i,l in enumerate(L) for k in np.where(np.abs(np.log(np.array(l['freq'])/FL[i]))<np.log(1.10))[0])))
    S=list(cl[np.argsort(-E[cl])][:N]); spare=[k for k in np.argsort(E) if k not in cl]
    while len(S)<N: S.append(spare.pop(0))
    fixed=[]
    # a pole's decay far from the other layers' (outside 1/2..2x their median) is a failed fit (15" v1: the
    # fundamental at the 0.5 floor against 1.6-2.0 in every other layer): the nearest sound layer's decay instead
    Dmed=np.median([Ms[i][:,1] for i in good],axis=0)
    soundD=lambda i,q: i in good and 0.5*Dmed[q]<=Ms[i][q,1]<=2*Dmed[q]
    for i in range(nl):
        for q in range(min(N,len(Ms[i]))):
            if len(Ms[i])==N and not (0.5*Dmed[q]<=Ms[i][q,1]<=2*Dmed[q]):
                j=min([j for j in range(nl) if soundD(j,q)],key=lambda j:abs(j-i)); Ms[i][q,1]=Ms[j][q,1]; fixed.append('v%d:d%d'%(i+1,q))
    for i,l in enumerate(L):
        F=np.array(l['freq']); D=np.array(l['decay'])
        if i in good: Fc,Dc=Ms[i][:,0],Ms[i][:,1]
        else:   # poles that strayed from the reference (> 1.5 %): at the reference, decays from the nearest good layer
            j=min(good,key=lambda q:abs(q-i)); Fc,Dc=(rel*FL[i]).copy(),Ms[j][:,1].copy(); M=Ms[i]
            for q in range(N):
                c=[r for r in M if abs(np.log(r[0]/Fc[q]))<np.log(1.015)]
                if c: r=min(c,key=lambda r:abs(np.log(r[0]/Fc[q]))); Fc[q],Dc[q]=r[0],r[1]
                else: fixed.append('v%d:%.0fHz'%(i+1,Fc[q]))
        for q,k in enumerate(S): F[k],D[k]=Fc[q],Dc[q]
        D=np.maximum(D,0.5)                                    # no slot rings past ~14 s (the longest T60 here is ~6 s)
        # all the layer's amplitudes re-solved with the final cluster in place (other cluster slots silent)
        xu,t0=XS[i]; on=use.copy(); on[cl]=False; on[S]=True
        start=t0+int(0.003*SR); n=min(len(xu)-start-int(0.12*SR),int(3.0*SR))
        A=np.zeros(len(F)); P=np.zeros(len(F)); a_,p_=ls_amps(xu[start:],F[on],D[on],n); dt=(start-t0)/SR
        A[on]=a_*np.exp(D[on]*dt); P[on]=p_-2*np.pi*F[on]*dt
        l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist())
    rep.append('poles at %s x f_inf; refitted at the reference: %s'%(' '.join('%.4f'%q for q in rel),fixed or 'none'))
    json.dump(m,open(path,'w')); print(drum,'cluster %d poles in every layer (auto %s)'%(N,auto)); print('\n'.join('   '+r for r in rep),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: run(d)
