"""Octoban refit v3 (2026-11-23): strong partials re-estimated per band (baseband ESPRIT over the whole note, so
fast + slow components of beating pairs are both kept), remaining slots solved on the residual from 3 ms,
click + noise recomputed. Starts from models_oct_v2_backup."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model
from scipy.signal import butter, sosfiltfilt, hilbert
from oct_refit_lib import peaks
DEC=16; FD=SR/DEC; NPB=int(os.environ.get('NPB','3'))
from scipy.optimize import least_squares
from scipy.ndimage import uniform_filter1d
def band_fit(xs,fc,bw,a,b):
    s=sosfiltfilt(butter(3,[fc*(1-bw),fc*(1+bw)],'band',fs=SR,output='sos'),xs)
    z=hilbert(s)*np.exp(-2j*np.pi*fc*np.arange(len(s))/SR); zz=z[::DEC][int(a*FD):int(b*FD)]
    t=a+np.arange(len(zz))/FD
    env=uniform_filter1d(np.abs(zz),max(3,int(0.02*FD))); wt=1/np.maximum(env,env.max()*10**(-35/20))
    def design(p):
        n=len(p)//2; f=p[:n]; dd=np.exp(p[n:]); return np.exp((-dd[None,:]+2j*np.pi*f[None,:])*t[:,None])
    def solve(p):
        Bm=design(p); Bw=Bm*wt[:,None]; c=np.linalg.lstsq(Bw,zz*wt,rcond=None)[0]; return c,(zz-Bm@c)*wt
    def res(p): r=solve(p)[1]; return np.r_[r.real,r.imag]
    best=None; out=[]
    p0=esprit(zz,min(150,len(zz)//3),thr_db=-40,maxorder=6)
    fe=np.angle(p0)*FD/(2*np.pi); de=-np.log(np.abs(p0))*FD; ok=(np.abs(fe)<fc*bw*0.8)&(de>0.5)&(de<100); fe,de=fe[ok],de[ok]
    for n in (1,2,3):
        inits=[]
        if len(fe)>=n:
            o=np.argsort(de)[:n] if n>1 else [int(np.argmin(np.abs(fe)))]; inits.append(np.r_[fe[o],np.log(de[o])])
        inits.append(np.r_[np.linspace(-0.3,0.3,n)*fc*bw if n>1 else [0.0],np.log(np.geomspace(4,30,n))])
        for p in inits:
            lo=np.r_[[-fc*bw*0.8]*n,[np.log(0.3)]*n]; hi=np.r_[[fc*bw*0.8]*n,[np.log(6.91/0.06)]*n]
            p=np.clip(p,lo+1e-6,hi-1e-6)
            try: r=least_squares(res,p,bounds=(lo,hi),max_nfev=300)
            except Exception: continue
            cost=np.sum(r.fun**2)
            if best is None or cost<best[n-1 if False else 0]*(1 if n==len(out) else 1): pass
            if len(out)<n: out.append((cost,r.x))
            elif cost<out[n-1][0]: out[n-1]=(cost,r.x)
    # model order: accept an extra pole only if it lowers weighted cost by >25 %
    def valid(px):
        c,_=solve(px); n=len(px)//2; f=px[:n]; dd=np.exp(px[n:])
        if np.max(np.abs(c))>2.5*np.max(np.abs(zz)): return False      # cancelling pair
        for i in range(n):
            for j in range(i+1,n):
                if abs(f[i]-f[j])<0.7 and max(dd[i],dd[j])/min(dd[i],dd[j])<1.5: return False
        return True
    res_all=[]
    for k,(cost,px) in enumerate(out):
        c,_=solve(px); n=len(px)//2
        res_all.append(dict(n=n,cost=cost,valid=valid(px),M=np.c_[fc+px[:n],np.exp(px[n:]),np.abs(c),np.angle(c)]))
    return res_all
def pick(res_all,force=None):
    if force is None:
        sel=res_all[0]
        for r in res_all[1:]:
            if r['cost']<0.75*sel['cost'] and r['valid']: sel=r
        return sel
    ok=[r for r in res_all if r['n']<=force and (r['valid'] or r['n']==1)]
    return max(ok,key=lambda r:r['n'])
import pickle
CF='oct_bandfit_cache.pkl'; CACHE=pickle.load(open(CF,'rb')) if os.path.exists(CF) else {}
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
    # band fits for every layer, then match poles to slots across layers (from the middle layer outwards)
    # so a slot keeps the same physical component between velocity layers (avoids cancellation when interpolating)
    import itertools
    ASG={}; BANDN=[]
    for bi,(c,bw) in enumerate(zip(C,BW)):
        Ms=[]
        for i in range(nl):
            x=X[i]; xs=x[T0[i]:]; b=len(xs)/SR-0.12; key=f'{d}|{i}|{c:.2f}|{bw:.4f}'
            key='all|'+key
            if key not in CACHE: CACHE[key]=band_fit(xs,c,bw,0.004,b)
            Ms.append(CACHE[key])
        auto=[pick(r)['n'] for r in Ms]; nf=int(np.ceil(np.median(auto))) if os.environ.get('CONSIST','1')!='0' else None
        Ms=[pick(r,nf)['M'] for r in Ms]; BANDN.append((round(c),auto,nf))
        mid=nl//2; M=Ms[mid]; M=M[np.argsort(M[:,1])] if len(M) else M
        rows=[M[j] if j<len(M) else None for j in range(NPB)]; ASG[(bi,mid)]=rows
        ref_fd=[(r[0],r[1]) if r is not None else (c,6.91/0.3) for r in rows]
        for order in (range(mid-1,-1,-1),range(mid+1,nl)):
            ref=list(ref_fd)
            for i in order:
                M=Ms[i]; best=None
                for perm in itertools.permutations(range(NPB),len(M)):
                    cost=sum(100*abs(np.log(M[q][0]/ref[perm[q]][0]))+0.5*abs(np.log(M[q][1]/ref[perm[q]][1])) for q in range(len(M)))
                    if best is None or cost<best[0]: best=(cost,perm)
                rows=[None]*NPB
                if best:
                    for q,slot in enumerate(best[1]): rows[slot]=M[q]
                ASG[(bi,i)]=rows
                ref=[(r[0],r[1]) if r is not None else ref[j] for j,r in enumerate(rows)]
    rep=[]
    for i,l in enumerate(L):
        x=X[i]; t0=T0[i]; xs=x[t0:]; b=len(xs)/SR-0.12
        F=np.array(l['freq']); D=np.array(l['decay']); A=np.array(l['amp']); P=np.array(l['phase'])
        # 1. strong partials from band fits
        for c,bw,slots in zip(C,BW,alloc):
            bi=C.index(c); rows=ASG[(bi,i)]
            for j,k in enumerate(slots):
                if rows[j] is not None: F[k],D[k],A[k],P[k]=rows[j]
                else:   # empty: park at the nearest layer's value for this slot, silent
                    nb=[ASG[(bi,i2)][j] for i2 in sorted(range(nl),key=lambda q:abs(q-i)) if ASG[(bi,i2)][j] is not None]
                    F[k],D[k],A[k],P[k]=(nb[0][0],nb[0][1],0.0,0.0) if nb else (c,6.91/0.3,0.0,0.0)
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
        if os.environ.get('RCAP','0')!='0':
            # rest slots may not ring longer than the original does locally (band envelope slope around the slot)
            for k in rest:
                if F[k]>3000: continue
                bwk=0.04; s_=sosfiltfilt(butter(3,[F[k]*(1-bwk),F[k]*(1+bwk)],'band',fs=SR,output='sos'),xs)
                e_=np.abs(hilbert(s_)); a_,c_=int(0.02*SR),int(min(b,float(os.environ.get('RCAPW','9')))*SR)
                db_=20*np.log10(e_[a_:c_]+1e-12); sl=np.polyfit(np.arange(a_,c_)/SR,db_,1)[0]
                if sl<0: D[k]=max(D[k],-sl/8.686)
        st=int(float(os.environ.get('RST','0.003'))*SR); n=int(b*SR)-st; t=(st+np.arange(n))/SR
        Bm=np.empty((n,2*len(rest)))
        for j,k in enumerate(rest):
            e=np.exp(-D[k]*t); Bm[:,2*j]=e*np.cos(2*np.pi*F[k]*t); Bm[:,2*j+1]=e*np.sin(2*np.pi*F[k]*t)
        tgt=(xs-ys)[st:st+n]; wts=np.ones(n); wts[:max(0,int(0.010*SR)-st)]=float(os.environ.get('W0','1'))
        Bm=Bm*wts[:,None]; tgt=tgt*wts; lam=1e-3*np.mean(np.sum(Bm*Bm,0))
        cc=np.linalg.solve(Bm.T@Bm+lam*np.eye(Bm.shape[1]),Bm.T@tgt)
        for j,k in enumerate(rest): A[k]=np.hypot(cc[2*j],cc[2*j+1]); P[k]=np.arctan2(-cc[2*j+1],cc[2*j])
        if os.environ.get('GLS','0')!='0':
            # 3. joint amplitude/phase solve of ALL slots from the onset, envelope-weighted so the quiet late ring
            #    counts as much as the attack (f/d stay as fitted)
            idx=[k for k in range(K) if A[k]>0]; n=int(b*SR); t=np.arange(n)/SR
            Bm=np.empty((n,2*len(idx)))
            for j,k in enumerate(idx):
                e=np.exp(-D[k]*t); Bm[:,2*j]=e*np.cos(2*np.pi*F[k]*t); Bm[:,2*j+1]=e*np.sin(2*np.pi*F[k]*t)
            from scipy.ndimage import maximum_filter1d
            ev=uniform_filter1d(maximum_filter1d(np.abs(xs[:n]),int(0.01*SR)),int(0.01*SR))
            fl=float(os.environ.get('GFLOOR','30')); wv=1/np.maximum(ev,ev.max()*10**(-fl/20))
            wv[:int(0.010*SR)]*=float(os.environ.get('GW0','1'))
            Bw=Bm*wv[:,None]; lam=1e-4*np.mean(np.sum(Bw*Bw,0))
            cc=np.linalg.solve(Bw.T@Bw+lam*np.eye(Bw.shape[1]),Bw.T@(xs[:n]*wv))
            for j,k in enumerate(idx): A[k]=np.hypot(cc[2*j],cc[2*j+1]); P[k]=np.arctan2(-cc[2*j+1],cc[2*j])
        yy=np.zeros(len(xs))
        for k in range(K):
            if A[k]>0: yy+=A[k]*np.exp(-D[k]*tt)*np.cos(2*np.pi*F[k]*tt+P[k])
        y=np.r_[np.zeros(t0),yy]; r=x-y
        rn=r.copy(); fz=int(0.020*SR); rn[t0:t0+fz]*=np.linspace(0,1,fz)**2
        nb=[bb for bb in band_env_model(rn,t0) if bb['lo']>=180]
        for bb in nb: bb['decay']=max(bb['decay'],6.91/(1.0 if d.startswith(('SNRE','RIM')) else 0.35))
        Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        A[A<=0]=0.0
        l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist(),noise=nb,click=click.astype(np.float32).tolist(),
                 snr=float(10*np.log10(np.sum(x**2)/np.sum(r**2))))
        rep.append('v%d snr %.1f burst %.2f click pk %.2f'%(i+1,l['snr'],np.max(np.abs(yy[:fz]))/np.max(np.abs(xs)),np.abs(click).max()))
    m['fix']='v2 + oct v3: strong partials re-estimated per band (fast+slow pairs), rest on residual, click/noise recomputed'
    json.dump(m,open(path,'w')); print(d,'bands (centre, auto orders, used)',BANDN); print('\n'.join(rep))
pickle.dump(CACHE,open(CF,'wb'))
