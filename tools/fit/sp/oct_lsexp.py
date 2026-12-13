import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work')
from modal import *
from scipy.signal import butter, sosfiltfilt, hilbert
from oct_refit_lib import peaks
def solve(x,t0,F,D,idx,start,W0,lam_r,lp=None):
    n_end=len(x)-int(0.12*SR); n=n_end-t0; t=np.arange(n)/SR
    B=np.empty((n,2*len(idx)))
    for j,k in enumerate(idx):
        e=np.exp(-D[k]*t); B[:,2*j]=e*np.cos(2*np.pi*F[k]*t); B[:,2*j+1]=e*np.sin(2*np.pi*F[k]*t)
    tgt=x[t0:t0+n].copy()
    if lp: e20=int(0.02*SR); tgt[:e20]=sosfiltfilt(butter(4,lp,'low',fs=SR,output='sos'),x[t0:t0+n])[:e20]
    wts=np.ones(n); wts[:int(start*SR)]=0; wts[int(start*SR):int((start+0.01)*SR)]*=W0
    Bw=B*wts[:,None]; lam=lam_r*np.mean(np.sum(Bw*Bw,0)); c=np.linalg.solve(Bw.T@Bw+lam*np.eye(B.shape[1]),Bw.T@(tgt*wts))
    A=np.zeros(len(F)); P=np.zeros(len(F)); A[idx]=np.hypot(c[0::2],c[1::2]); P[idx]=np.arctan2(-c[1::2],c[0::2])
    tt=np.arange(len(x)-t0)/SR; y=np.zeros(len(tt))
    for k in idx: y+=A[k]*np.exp(-D[k]*tt)*np.cos(2*np.pi*F[k]*tt+P[k])
    return A,P,y
def env(y,f,bw=0.04): return np.abs(hilbert(sosfiltfilt(butter(3,[f*(1-bw),f*(1+bw)],'band',fs=SR,output='sos'),y)))
def evaluate(xs,y,pk):
    e20=int(0.02*SR); b=len(xs)/SR-0.12
    burst=np.max(np.abs(y[:e20]))/np.max(np.abs(xs)); rms=np.sqrt(np.mean(y[:e20]**2)/np.mean(xs[:e20]**2))
    r=xs-y; snr=10*np.log10(np.sum(xs[e20:]**2)/np.sum(r[e20:]**2))
    errs=[]
    for f in pk:
        ex,ey=env(xs,f),env(y,f)
        for a,c in ((0.05,0.2),(0.2,0.4),(0.4,b)):
            i,j=int(a*SR),int(c*SR); errs.append(10*np.log10(np.mean(ey[i:j]**2)+1e-20)-10*np.log10(np.mean(ex[i:j]**2)+1e-20))
    errs=np.array(errs); return burst,rms,snr,np.sqrt(np.mean(errs**2)),np.max(np.abs(errs))
d=sys.argv[1]; m=json.load(open(f'models/{d}.json'))
for v in [int(a) for a in sys.argv[2:]]:
    l=m['layers'][v-1]; x,_=sf.read(f'wav/{d}_v{v}.wav'); t0=onset(x); xs=x[t0:]
    F=np.array(l['freq']); D=np.array(l['decay']); idx=np.where(np.array(l['amp'])>0)[0]
    pk=peaks(xs,0.1,len(xs)/SR-0.15,6)
    print(d[:16],'v',v,'peaks',np.round(pk).astype(int).tolist())
    for name,(st,w0,lr,lp) in dict(A_w12=(0,12,1e-4,None),B_w1=(0,1,1e-4,None),C_20ms=(0.02,1,1e-4,None),E_3ms=(0.003,1,1e-4,None),F_lp2k=(0,4,1e-4,2000),G_lp2k_r=(0,4,1e-2,2000),H_5ms=(0.005,1,1e-3,None)).items():
        A,P,y=solve(x,t0,F,D,idx,st,w0,lr,lp); print('   %-9s burst %.2f rms20 %.2f snr>20ms %5.1f bandErr rms %4.1f max %4.1f sumA %.1f'%((name,)+evaluate(xs,y,pk)+(A.sum(),)))
