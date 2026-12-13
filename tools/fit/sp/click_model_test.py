"""Feasibility: replace each layer's recorded 20 ms click with a modelled transient
(damped sinusoids from subband ESPRIT + band-limited noise burst with fitted envelopes)."""
import sys,json,numpy as np,soundfile as sf; sys.path.insert(0,'.')
from engine import ModalDrum, SR
from modal import esprit
from scipy.signal import butter,sosfilt,sosfiltfilt,firwin,fftconvolve
BANDS=[(80,250),(250,600),(600,1200),(1200,2200),(2200,3800),(3800,6000),(6000,9000),(9000,13000),(13000,19000)]
def fit_modes(c,n_fit):
    seg=c[:n_fit]; poles=[]
    for lo,hi in BANDS:
        fc=(lo+hi)/2; bw=hi-lo; n=np.arange(len(seg)); dec=max(1,int(SR/(2.5*bw*1.6)))
        h=firwin(129,min(0.99,(bw/2*1.2)/(SR/2))); z=fftconvolve(seg*np.exp(-2j*np.pi*fc*n/SR),h,'same')[::dec]
        if len(z)<24: continue
        p=esprit(z,L=len(z)//2,thr_db=-35,maxorder=8); fsd=SR/dec
        for q in p:
            f=fc+np.angle(q)*fsd/(2*np.pi); d=-np.log(abs(q))*fsd
            if lo<=f<hi and 6.91/0.15<d<6.91/0.002: poles.append((f,d))
    if not poles: return np.zeros((0,4))
    P=np.array(poles); t=np.arange(n_fit)/SR; B=np.empty((n_fit,2*len(P)))
    for k,(f,d) in enumerate(P): e=np.exp(-d*t); B[:,2*k]=e*np.cos(2*np.pi*f*t); B[:,2*k+1]=e*np.sin(2*np.pi*f*t)
    lam=1e-3*np.mean(np.sum(B*B,0)); cc=np.linalg.solve(B.T@B+lam*np.eye(B.shape[1]),B.T@seg)
    A=np.hypot(cc[0::2],cc[1::2]); ph=np.arctan2(-cc[1::2],cc[0::2]); keep=A>A.max()*0.02
    return np.c_[P[keep],A[keep],ph[keep]]
def synth_modes(M,n):
    t=np.arange(n)/SR; y=np.zeros(n)
    for f,d,a,p in M: y+=a*np.exp(-d*t)*np.cos(2*np.pi*f*t+p)
    return y
NB=[(lo,hi) for lo,hi in zip([180*2**(k/3) for k in range(0,24)],[180*2**((k+1)/3) for k in range(0,24)]) if lo<19000]
SOS=[butter(2,[lo,min(hi,20000)],'band',fs=SR,output='sos') for lo,hi in NB]
_r=np.random.default_rng(0).standard_normal(1<<16); BN=[1/np.sqrt(np.mean(sosfilt(s,_r)[2000:]**2)) for s in SOS]
def fit_burst(r,n_fit,frame=44):
    out=[]
    for (lo,hi),sos in zip(NB,SOS):
        y=sosfiltfilt(butter(4,[lo,min(hi,20000)],'band',fs=SR,output='sos'),r[:n_fit])
        nf=n_fit//frame; e=np.sqrt(np.mean(y[:nf*frame].reshape(nf,frame)**2,1))+1e-12
        k=int(np.argmax(e)); tail=20*np.log10(e[k:]/e[k])
        d=6.91/0.01 if len(tail)<3 else max(-np.polyfit(np.arange(len(tail))*frame/SR,tail,1)[0]/8.686,6.91/0.08)
        out.append((e[k],(k+0.5)*frame/SR,d))
    return out
def synth_burst(Bp,n,seed):
    rng=np.random.default_rng(seed); t=np.arange(n)/SR; y=np.zeros(n)
    for (pk,tp,d),sos,bn in zip(Bp,SOS,BN):
        env=np.where(t<tp,t/max(tp,1e-4),np.exp(-d*(t-tp)))*pk
        y+=sosfilt(sos,rng.standard_normal(n))*bn*env
    return y
def model_layer(c):
    n_fit=int(0.016*SR)
    M=fit_modes(c,n_fit); r=c-synth_modes(M,len(c)); Bp=fit_burst(r,n_fit); return M,Bp
def transient(model,vel,nl,vrange,n,seed):
    pos=(1-vel)*(nl-1); i=int(np.floor(pos)); i2=min(i+1,nl-1); fr=pos-i; g=10**(-vrange*(1-vel)**1.3/20)
    y=np.zeros(n)
    for w,j in ((1-fr,i),(fr,i2)):
        if w<1e-6: continue
        M,Bp=model[j]; y+=w*(synth_modes(M,n)+synth_burst(Bp,n,seed+j))
    return g*y
