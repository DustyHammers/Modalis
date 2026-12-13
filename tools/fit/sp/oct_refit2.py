"""Octoban refit v3 (2026-11-23): strong partials re-estimated per band (baseband ESPRIT over the whole note, so
fast + slow components of beating pairs are both kept), remaining slots solved on the residual from 3 ms,
click + noise recomputed. Starts from models_oct_v2_backup."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model
from scipy.signal import butter, sosfiltfilt, hilbert
from oct_refit_lib import peaks
DEC=16; FD=SR/DEC; NPB=3
def band_fit(xs,fc,bw,a,b):
    s=sosfiltfilt(butter(3,[fc*(1-bw),fc*(1+bw)],'band',fs=SR,output='sos'),xs)
    z=hilbert(s)*np.exp(-2j*np.pi*fc*np.arange(len(s))/SR); zz=z[::DEC][int(a*FD):int(b*FD)]
    p=esprit(zz,min(150,len(zz)//3),thr_db=-36,maxorder=NPB+2)
    F=fc+np.angle(p)*FD/(2*np.pi); D=-np.log(np.abs(p))*FD
    ok=(np.abs(F-fc)<fc*bw*0.8)&(D>0.3)&(D<6.91/0.06); F,D=F[ok],D[ok]
    if not len(F): return np.zeros((0,4))
    t=a+np.arange(len(zz))/FD; Bm=np.exp((-D[None,:]+2j*np.pi*(F[None,:]-fc))*t[:,None])
    c=np.linalg.lstsq(Bm,zz,rcond=None)[0]
    keep=np.argsort(-np.abs(c))[:NPB]; F,D,c=F[keep],D[keep],c[keep]
    # real mode a*cos(2pi f t + ph): analytic = a e^{j ph} e^{j2pi f t}; c is at baseband with t from 0
    return np.c_[F,D,np.abs(c),np.angle(c)]
for d in sys.argv[1:]:
    path=f'models/{d}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L); K=len(L[0]['freq'])
    X=[onset_cut for onset_cut in []]; X=[];T0=[];PK=[]
    for i in range(nl):
        x,_=sf.read(f'wav/{d}_v{i+1}.wav'); t0=onset(x); X.append(x); T0.append(t0)
        PK+=peaks(x[t0:],0.05,len(x[t0:])/SR-0.15,8,flo=70,fhi=1600)
    PK=sorted(PK); cl=[]
    for f in PK:
        if cl and f/cl[-1][-1]<1.02: cl[-1].append(f)
        else: cl.append([f])
    C=[float(np.median(c)) for c in cl if len(c)>=3]
    BW=[min(0.04,0.45*min([abs(c2/c-1) for c2 in C if c2!=c]+[1])) for c in C]
    # slot allocation: per centre NPB slots; prefer existing slots inside the band, then the weakest slots
    E=np.max([np.array(l['amp'])**2/np.maximum(np.array(l['decay']),0.5) for l in L],axis=0)
    F0=np.array(L[nl//2]['freq']); taken=set(); alloc=[]
    for c,bw in zip(C,BW):
        inb=[k for k in np.argsort(-E) if abs(F0[k]/c-1)<bw and k not in taken][:NPB]; taken|=set(inb); alloc.append(inb)
    weak=[k for k in np.argsort(E) if k not in taken]
    for a in alloc:
        while len(a)<NPB: k=weak.pop(0); a.append(k); taken.add(k)
    inband=lambda f: any(abs(f/c-1)<bw for c,bw in zip(C,BW))
    rep=[]
    for i,l in enumerate(L):
        x=X[i]; t0=T0[i]; xs=x[t0:]; b=len(xs)/SR-0.12
        F=np.array(l['freq']); D=np.array(l['decay']); A=np.array(l['amp']); P=np.array(l['phase'])
        # 1. strong partials from band fits
        for c,bw,slots in zip(C,BW,alloc):
            M=band_fit(xs,c,bw,0.004,b); M=M[np.argsort(M[:,1])] if len(M) else M   # slowest first
            for j,k in enumerate(slots):
                if j<len(M): F[k],D[k],A[k],P[k]=M[j]
                else: F[k],D[k],A[k],P[k]=c,6.91/0.3,0.0,0.0
        # other slots inside a strong band are dropped (the band fit owns that band)
        own=set(k for s in alloc for k in s)
        for k in range(K):
            if k not in own and inband(F[k]): A[k]=0.0
        tt=np.arange(len(xs))/SR
        ys=np.zeros(len(xs))
        for k in own:
            if A[k]>0: ys+=A[k]*np.exp(-D[k]*tt)*np.cos(2*np.pi*F[k]*tt+P[k])
        # 2. remaining slots solved on the residual, from 3 ms (as the original analysis)
        rest=[k for k in range(K) if k not in own and A[k]>0]
        st=int(0.003*SR); n=int(b*SR)-st; t=(st+np.arange(n))/SR
        Bm=np.empty((n,2*len(rest)))
        for j,k in enumerate(rest):
            e=np.exp(-D[k]*t); Bm[:,2*j]=e*np.cos(2*np.pi*F[k]*t); Bm[:,2*j+1]=e*np.sin(2*np.pi*F[k]*t)
        tgt=(xs-ys)[st:st+n]; lam=1e-3*np.mean(np.sum(Bm*Bm,0))
        cc=np.linalg.solve(Bm.T@Bm+lam*np.eye(Bm.shape[1]),Bm.T@tgt)
        for j,k in enumerate(rest): A[k]=np.hypot(cc[2*j],cc[2*j+1]); P[k]=np.arctan2(-cc[2*j+1],cc[2*j])
        yy=np.zeros(len(xs))
        for k in range(K):
            if A[k]>0: yy+=A[k]*np.exp(-D[k]*tt)*np.cos(2*np.pi*F[k]*tt+P[k])
        y=np.r_[np.zeros(t0),yy]; r=x-y
        rn=r.copy(); fz=int(0.020*SR); rn[t0:t0+fz]*=np.linspace(0,1,fz)**2
        nb=[bb for bb in band_env_model(rn,t0) if bb['lo']>=180]
        for bb in nb: bb['decay']=max(bb['decay'],6.91/0.35)
        Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        A[A<=0]=0.0
        l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist(),noise=nb,click=click.astype(np.float32).tolist(),
                 snr=float(10*np.log10(np.sum(x**2)/np.sum(r**2))))
        rep.append('v%d snr %.1f burst %.2f click pk %.2f'%(i+1,l['snr'],np.max(np.abs(yy[:fz]))/np.max(np.abs(xs)),np.abs(click).max()))
    m['fix']='v2 + oct v3: strong partials re-estimated per band (fast+slow pairs), rest on residual, click/noise recomputed'
    json.dump(m,open(path,'w')); print(d,'bands',[round(c) for c in C]); print('\n'.join(rep))
