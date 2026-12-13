"""Octoban refit (2026-11-23): add the slow late-ringing partials the originals have (beating pairs where the
model only had the fast component), solve amplitudes from the onset, recompute click + noise."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from pipeline import band_env_model
from scipy.signal import butter, sosfiltfilt, hilbert
DEC=32; FD=SR/DEC
def Wt(t,l): return sum(g*ta*(1-np.exp(-t/ta)) for g,ta in ((l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))) if g>0)
def peaks(x,a,b,n=6,flo=70,fhi=1500):
    seg=x[int(a*SR):int(b*SR)]; S=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),1<<16)); f=np.fft.rfftfreq(1<<16,1/SR)
    S[(f<flo)|(f>fhi)]=0; out=[]; top=S.max()
    for _ in range(n):
        i=int(np.argmax(S));
        if S[i]<top*10**(-40/20): break
        out.append(f[i]); S[max(0,i-60):i+60]=0
    return out
def band_poles(x,fc,a,b,bw=0.05):
    s=sosfiltfilt(butter(3,[fc*(1-bw),fc*(1+bw)],'band',fs=SR,output='sos'),x)
    z=hilbert(s)*np.exp(-2j*np.pi*fc*np.arange(len(s))/SR); z=z[::DEC][int(a*FD):int(b*FD)]
    if len(z)<60: return []
    p=esprit(z,min(120,len(z)//3),thr_db=-40,maxorder=4)
    F=fc+np.angle(p)*FD/(2*np.pi); D=-np.log(np.abs(p))*FD
    ok=(np.abs(F-fc)<fc*bw)&(D>0.3)&(D<60)
    F,D=F[ok],D[ok]
    if not len(F): return []
    t=np.arange(len(z))/FD; B=np.exp((-D[None,:]+2j*np.pi*(F[None,:]-fc))*t[:,None])
    c=np.linalg.lstsq(B,z,rcond=None)[0]
    return sorted(zip(F,D,np.abs(c)),key=lambda r:-r[2])
for d in sys.argv[1:]:
    path=f'models/{d}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L); K=len(L[0]['freq'])
    X=[];T0=[];late=[]
    for i,l in enumerate(L):
        x,_=sf.read(f'wav/{d}_v{i+1}.wav'); t0=onset(x); X.append(x); T0.append(t0); xs=x[t0:]; b=len(xs)/SR-0.12
        lp=[]
        for fc in peaks(xs,0.25,b):
            P=band_poles(xs,fc,0.30,b)
            if P: lp.append((P[0][0],P[0][1]))
        late.append(lp)
    # cluster late poles across layers
    allf=sorted(f for lp in late for f,_ in lp); clusters=[]
    for f in allf:
        if clusters and f/clusters[-1][-1]<1.015: clusters[-1].append(f)
        else: clusters.append([f])
    cf=[float(np.median(c)) for c in clusters if len(c)>=2]
    # slot energy across layers -> repurpose the weakest slots
    E=np.max([np.array(l['amp'])**2/np.maximum(np.array(l['decay']),0.5) for l in L],axis=0)
    free=list(np.argsort(E)); added=[]
    for c in cf:
        k=int(free.pop(0)); added.append((round(c,1),k))
        for i,l in enumerate(L):
            cand=[(f,dd) for f,dd in late[i] if abs(f/c-1)<0.015]
            if cand: f,dd=cand[0]
            else:
                f=c; F=np.array(l['freq']); near=np.abs(F/c-1)<0.03; dd=float(np.min(np.array(l['decay'])[near])) if near.any() else 6.91/0.6
            l['freq'][k]=float(f); l['decay'][k]=float(dd); l['amp'][k]=1e-6
    rep=[]
    for i,l in enumerate(L):
        x=X[i]; t0=T0[i]; n_end=len(x)-int(0.12*SR)
        F=np.array(l['freq']); D=np.array(l['decay']); w=np.array(l.get('glide_w',np.ones(K))); use=np.array(l['amp'])>0
        n=min(n_end-t0,int(3.0*SR)); t=np.arange(n)/SR; W=Wt(t,l); idx=np.where(use)[0]
        B=np.empty((n,2*len(idx)))
        for j,k in enumerate(idx):
            ph=2*np.pi*F[k]*(t+w[k]*W); e=np.exp(-D[k]*t); B[:,2*j]=e*np.cos(ph); B[:,2*j+1]=e*np.sin(ph)
        wts=np.ones(n); wts[:int(0.010*SR)]=12.0
        Bw=B*wts[:,None]; lam=1e-4*np.mean(np.sum(Bw*Bw,0)); c=np.linalg.solve(Bw.T@Bw+lam*np.eye(B.shape[1]),Bw.T@(x[t0:t0+n]*wts))
        A=np.zeros(K); P=np.zeros(K); A[idx]=np.hypot(c[0::2],c[1::2]); P[idx]=np.arctan2(-c[1::2],c[0::2])
        tt=np.arange(len(x)-t0)/SR; WW=Wt(tt,l); yy=np.zeros(len(tt))
        for k in idx: yy+=A[k]*np.exp(-D[k]*tt)*np.cos(2*np.pi*F[k]*(tt+w[k]*WW)+P[k])
        y=np.r_[np.zeros(t0),yy]; r=x-y
        rn=r.copy(); fz=int(0.020*SR); rn[t0:t0+fz]*=np.linspace(0,1,fz)**2
        nb=[bb for bb in band_env_model(rn,t0) if bb['lo']>=180]
        for bb in nb: bb['decay']=max(bb['decay'],6.91/0.35)
        Lc=int(0.02*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        l.update(amp=A.tolist(),phase=P.tolist(),noise=nb,click=click.astype(np.float32).tolist(),snr=float(10*np.log10(np.sum(x**2)/np.sum(r**2))))
        rep.append('v%d snr %.1f maxA %.2f click pk %.3f late %s'%(i+1,l['snr'],A.max(),np.abs(click).max(),[(round(f),round(6.91/dd,2)) for f,dd in late[i]]))
    m['fix']=m.get('fix','')+' + oct v3: slow late partials added, amplitudes from onset, click/noise recomputed'
    json.dump(m,open(path,'w')); print(d,'added',added); print('\n'.join(rep))
