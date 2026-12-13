import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from modal import *
f='wav/TOM_732_SPtom4_DRY7S_v1.wav'
x,_=sf.read(f); t0=onset(x); f0=fundamental(x,t0); finf,g,tau=glide_fit(x,t0,f0)
y=np.r_[np.zeros(0),sf.read('ana/TOM_732_SPtom4_DRY7S_v1__modal64.wav')[0]]
fig,ax=plt.subplots(3,1,figsize=(18,12))
for s,c,nm in ((x,'b','orig'),(y,'r','modal')):
    sos=butter(3,[f0*0.7,f0*1.5],'band',fs=SR,output='sos'); b=sosfiltfilt(sos,s[t0:]); a=hilbert(b)
    inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/2/np.pi,int(SR/f0)); t=np.arange(len(inst))/SR
    ax[0].plot(t,inst,c,lw=.7,label=nm); ax[1].plot(t,20*np.log10(np.abs(a[:-1])+1e-9),c,lw=.7)
tt=np.arange(int(0.6*SR))/SR; ax[0].plot(tt,finf*(1+g*np.exp(-tt/tau)),'k--'); ax[0].set_ylim(90,160); ax[0].set_xlim(0,1); ax[1].set_xlim(0,1); ax[0].legend()
ax[2].plot(np.arange(3000)/SR,x[t0:t0+3000],'b',lw=.7); ax[2].plot(np.arange(3000)/SR,y[t0:t0+3000],'r',lw=.7)
plt.tight_layout(); plt.savefig('dbg_tom.png',dpi=45); print(finf,g,tau)
