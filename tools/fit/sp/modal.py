import numpy as np
from scipy.signal import firwin, fftconvolve
SR=44100
def esprit(z, L, thr_db=-46, maxorder=12):
    N=len(z)
    H=np.lib.stride_tricks.sliding_window_view(z,L).T
    R=H@H.conj().T
    w,U=np.linalg.eigh(R); w=w[::-1]; U=U[:,::-1]
    s=np.sqrt(np.maximum(w,0))
    order=int(np.clip(np.sum(s>s[0]*10**(thr_db/20)),1,maxorder))
    Us=U[:,:order]
    Phi=np.linalg.lstsq(Us[:-1],Us[1:],rcond=None)[0]
    p=np.linalg.eigvals(Phi)
    return p[(np.abs(p)<0.99999)&(np.abs(p)>1e-3)]
def onset(x,thr=0.02):
    return int(np.argmax(np.abs(x)>thr*np.max(np.abs(x))))
def basis(F,D,n,sr=SR):
    t=np.arange(n)/sr
    B=np.empty((n,2*len(F)))
    for k,(f,d) in enumerate(zip(F,D)):
        e=np.exp(-d*t); B[:,2*k]=e*np.cos(2*np.pi*f*t); B[:,2*k+1]=e*np.sin(2*np.pi*f*t)
    return B
def ls_amps(x,F,D,n):
    B=basis(F,D,n); c=np.linalg.lstsq(B,x[:n],rcond=None)[0]
    a=c[0::2]; b=c[1::2]
    return np.hypot(a,b), np.arctan2(-b,a)
def find_poles(x,t0,start,fmin=25,fmax=12000,maxdur=1.5,dmax=400):
    edges=[fmin]
    while edges[-1]<fmax: edges.append(max(edges[-1]*1.3,edges[-1]+50))
    seg=x[t0:t0+int((maxdur+0.3)*SR)]
    n=np.arange(len(seg)); poles=[]
    for lo,hi in zip(edges[:-1],edges[1:]):
        fc=(lo+hi)/2; bw=hi-lo; guard=0.4*bw
        dec=max(1,int(SR/(2.5*(bw+2*guard))))
        ntap=int(6*SR/(guard))|1          # transition ~ guard
        h=firwin(ntap,(bw/2+guard*0.5)/(SR/2))
        z=fftconvolve(seg*np.exp(-2j*np.pi*fc*n/SR),h,'same')
        i0=max(start-t0, ntap//2)        # skip attack smear of zero-phase filter
        zd=z[i0::dec][:int(maxdur*SR/dec)]
        if len(zd)<40: continue
        p=esprit(zd,L=min(len(zd)//2,400))
        fsd=SR/dec
        for q in p:
            f=fc+np.angle(q)*fsd/(2*np.pi); d=-np.log(abs(q))*fsd
            if lo<=f<hi and d<dmax: poles.append((f,d))
    return np.array(poles) if poles else np.zeros((0,2))
def analyze(x, skip_ms=3.0, maxdur=1.5, floor_db=-60):
    t0=onset(x); start=t0+int(skip_ms*1e-3*SR)
    P=find_poles(x,t0,start,maxdur=maxdur)
    # merge near-duplicates
    P=P[np.argsort(P[:,0])]; keep=[]
    for f,d in P:
        if keep and abs(f-keep[-1][0])<0.15 and abs(d-keep[-1][1])<0.5*max(d,keep[-1][1])+1: continue
        keep.append([f,d])
    P=np.array(keep)
    n=min(len(x)-start,int(maxdur*SR))
    xs=x[start:]
    A,ph=ls_amps(xs,P[:,0],P[:,1],n)
    E=A**2/(4*np.maximum(P[:,1],0.5))
    sel=E>E.max()*10**(floor_db/10)
    P=P[sel]
    A,ph=ls_amps(xs,P[:,0],P[:,1],n)
    # refer to onset
    dt=(start-t0)/SR
    A=A*np.exp(P[:,1]*dt); ph=ph-2*np.pi*P[:,0]*dt
    M=np.c_[P,A,ph]
    return t0,M
def synth(M,n,t0=0,sr=SR):
    t=np.arange(n-t0)/sr; y=np.zeros(n)
    for f,d,A,ph in M:
        y[t0:]+=A*np.exp(-d*t)*np.cos(2*np.pi*f*t+ph)
    return y

# ---------------- pitch-glide (tension modulation) handling ----------------
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.optimize import least_squares
from scipy.ndimage import uniform_filter1d
def fundamental(x,t0):
    """strongest low partial in the late, stable part of the sound"""
    seg=x[t0+int(0.15*SR):t0+int(0.15*SR)+int(0.5*SR)]
    if len(seg)<4096: seg=x[t0:]
    P=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),1<<18)); fr=np.fft.rfftfreq(1<<18,1/SR)
    m=(fr>25)&(fr<1500); k=np.argmax(P*m); return fr[k]
def glide_fit(x,t0,f0):
    sos=butter(3,[f0*0.7,f0*1.6],'band',fs=SR,output='sos'); y=sosfiltfilt(sos,x[t0:])
    a=hilbert(y); env=np.abs(a)
    inst=np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi)
    inst=uniform_filter1d(inst,int(SR/f0))   # one-period smoothing
    t=np.arange(len(inst))/SR
    i0=int(0.006*SR); i1=min(len(inst),int(0.6*SR))
    env_db=20*np.log10(env[:len(inst)]/env.max()+1e-12)
    w=(env_db[i0:i1]>-40).astype(float)
    tt=t[i0:i1]; ff=inst[i0:i1]
    def res(p):
        finf,g,tau=p; return w*(finf*(1+g*np.exp(-tt/tau))-ff)
    r=least_squares(res,[f0,0.1,0.05],bounds=([f0*0.8,-0.2,0.005],[f0*1.2,1.5,0.5]))
    finf,g,tau=r.x
    return finf,g,tau
def warp_times(n,g,tau):
    """u(t)=t+g*tau*(1-exp(-t/tau)) in samples; returns t-sample positions for uniform u grid"""
    t=np.arange(n)/SR; u=t+g*tau*(1-np.exp(-t/tau))
    ug=np.arange(int(u[-1]*SR))/SR
    return np.interp(ug,u,t)*SR
def dewarp(x,t0,g,tau):
    y=x[t0:]; pos=warp_times(len(y),g,tau)
    return np.interp(pos,np.arange(len(y)),y)   # linear is fine: ratio<=1.5 and content mostly LF
def rewarp(yu,n,g,tau):
    t=np.arange(n)/SR; u=(t+g*tau*(1-np.exp(-t/tau)))*SR
    return np.interp(u,np.arange(len(yu)),yu,right=0)

# ---------------- two-stage glide (added 2026-11-23 for the gong drum) ----------------
# f(t) = f_inf * (1 + g1 e^{-t/tau1} + g2 e^{-t/tau2});  u(t) = t + g1 tau1 (1-e^{-t/tau1}) + g2 tau2 (1-e^{-t/tau2})
def _u(t,G): return t+sum(g*ta*(1-np.exp(-t/ta)) for g,ta in G if g>0)
def dewarp2(x,t0,G):
    y=x[t0:]; t=np.arange(len(y))/SR; u=_u(t,G); ug=np.arange(int(u[-1]*SR))/SR
    return np.interp(np.interp(ug,u,t)*SR,np.arange(len(y)),y)
def rewarp2(yu,n,G):
    t=np.arange(n)/SR; return np.interp(_u(t,G)*SR,np.arange(len(yu)),yu,right=0)
def glide_fit2(x,t0,f0):
    from scipy.optimize import least_squares
    sos=butter(3,[f0*0.7,f0*1.6],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,x[t0:]))
    inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi),int(2*SR/f0)); env=20*np.log10(np.abs(a[1:])/np.abs(a).max()+1e-12)
    t=np.arange(len(inst))/SR; i0=int(0.03*SR); i1=len(inst)-int(0.15*SR)
    w=(env[i0:i1]>-45).astype(float); tt=t[i0:i1]; ff=inst[i0:i1]
    r=least_squares(lambda p: w*(p[0]*(1+p[1]*np.exp(-tt/p[2])+p[3]*np.exp(-tt/p[4]))-ff),[f0*0.95,0.3,0.08,0.05,0.8],
                    bounds=([f0*0.7,0,0.01,0,0.3],[f0*1.3,0.8,0.3,0.2,4.0]))
    return r.x   # f_inf, g1, tau1, g2, tau2
