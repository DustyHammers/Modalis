"""Model the rim click: short high-frequency 'hoop' resonances taken from the first 25 ms of each original
rim-shot layer (above 1.5 kHz, T60 3-80 ms), fitted with ESPRIT + least squares. Stored per rim layer as
click_modes (f, d, A, phase), rendered as extra rim-only oscillators in the shared bank."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from scipy.signal import butter, sosfiltfilt
name=sys.argv[1]; ON=sys.argv[2]; M=json.load(open(f'models/{ON}.json'))
res=[]
for v in range(1,len(M['articulations']['rim']['layers'])+1):
    x,_=sf.read(f'wav/{name}_v{v}.wav'); t0=onset(x)
    hp=sosfiltfilt(butter(4,1500,'high',fs=SR,output='sos'),x)
    seg=hp[t0:t0+int(0.025*SR)]
    poles=[]
    for lo,hi in ((1500,2500),(2500,4000),(4000,6000),(6000,9000),(9000,13000)):
        fc=(lo+hi)/2; bw=hi-lo; n=np.arange(len(seg)); dec=max(1,int(SR/(2.5*bw*1.6)))
        h=firwin(129,(bw/2*1.2)/(SR/2)); z=fftconvolve(seg*np.exp(-2j*np.pi*fc*n/SR),h,'same')[::dec]
        if len(z)<30: continue
        p=esprit(z,L=len(z)//2,thr_db=-30,maxorder=6); fsd=SR/dec
        for q in p:
            f=fc+np.angle(q)*fsd/(2*np.pi); d=-np.log(abs(q))*fsd
            if lo<=f<hi and 6.91/0.08<d<6.91/0.003: poles.append((f,d))
    P=np.array(poles); t=np.arange(len(seg))/SR
    B=np.empty((len(t),2*len(P)))
    for k,(f,d) in enumerate(P): e=np.exp(-d*t); B[:,2*k]=e*np.cos(2*np.pi*f*t); B[:,2*k+1]=e*np.sin(2*np.pi*f*t)
    lam=1e-3*np.mean(np.sum(B*B,0)); c=np.linalg.solve(B.T@B+lam*np.eye(B.shape[1]),B.T@seg)
    A=np.hypot(c[0::2],c[1::2]); ph=np.arctan2(-c[1::2],c[0::2])
    keep=A>A.max()*0.05; P=P[keep]; A=A[keep]; ph=ph[keep]
    fit=sum(A[k]*np.exp(-P[k,1]*t)*np.cos(2*np.pi*P[k,0]*t+ph[k]) for k in range(len(A)))
    snr=10*np.log10(np.sum(seg**2)/np.sum((seg-fit)**2))
    M['articulations']['rim']['layers'][v-1]['click_modes']=np.c_[P,A,ph].tolist()
    res.append(f'v{v}: {len(A)} hoop modes {P[:,0].min():.0f}-{P[:,0].max():.0f} Hz, T60 {6.91/P[:,1].max()*1000:.0f}-{6.91/P[:,1].min()*1000:.0f} ms, fit {snr:.1f} dB')
M['articulations']['rim']['click_gain']=0.0   # 0 = as sampled (current sound); >0 adds the modelled hoop click on top
json.dump(M,open(f'models/{ON}.json','w'))
print('\n'.join(res))
