import sys, os, json, glob, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/newdrums/fit')
from modal import *
from scipy.signal import butter, sosfiltfilt, sosfilt
NB_EDGES=[50*2**(k/3) for k in range(0,27)]  # 50 Hz .. ~25 kHz third-octave edges
NB_EDGES=[e for e in NB_EDGES if e<20000]
def aweight(f):
    f2=np.asarray(f)**2
    ra=(12194**2*f2**2)/((f2+20.6**2)*np.sqrt((f2+107.7**2)*(f2+737.9**2))*(f2+12194**2))
    return ra/0.794
def synth_warped(M,n,t0,g,tau):
    yu=synth(M,n,t0)
    if g<=0: return yu
    return np.r_[np.zeros(t0),rewarp(yu[t0:],n-t0,g,tau)]
def refit(xu,t0,M,skip_ms=3.0,maxdur=1.5):
    start=t0+int(skip_ms*1e-3*SR); n=min(len(xu)-start,int(maxdur*SR))
    A,ph=ls_amps(xu[start:],M[:,0],M[:,1],n)
    dt=(start-t0)/SR
    return np.c_[M[:,:2],A*np.exp(M[:,1]*dt),ph-2*np.pi*M[:,0]*dt]
def band_env_model(r,t0,frame=88):
    out=[]
    for lo,hi in zip(NB_EDGES[:-1],NB_EDGES[1:]):
        sos=butter(4,[lo,min(hi,21000)],'band',fs=SR,output='sos')
        y=sosfiltfilt(sos,r[t0:])
        nf=len(y)//frame; e=np.sqrt(np.mean(y[:nf*frame].reshape(nf,frame)**2,1))+1e-9
        ldb=20*np.log10(e); pk=int(np.argmax(ldb[:int(0.15*SR/frame)]))
        seg=ldb[pk:]; end=np.argmax(seg<seg[0]-40) if np.any(seg<seg[0]-40) else len(seg)
        end=max(end,4)
        tt=np.arange(end)*frame/SR
        slope,icpt=np.polyfit(tt,seg[:end],1)
        d=max(-slope/8.686,1.0)          # nepers/s
        out.append(dict(lo=lo,hi=hi,peak_rms=float(10**(icpt/20)),t_peak=float(pk*frame/SR),decay=float(d)))
    return out
def synth_noise(model,n,t0,seed=1):
    rng=np.random.default_rng(seed); y=np.zeros(n)
    t=np.arange(n-t0)/SR
    for b in model:
        sos=butter(4,[b['lo'],min(b['hi'],21000)],'band',fs=SR,output='sos')
        w=sosfilt(sos,rng.standard_normal(n-t0))
        w/=np.sqrt(np.mean(w**2))+1e-12
        tp=max(b['t_peak'],0.0005)
        env=np.where(t<tp,t/tp,np.exp(-b['decay']*(t-tp)))*b['peak_rms']
        y[t0:]+=w*env
    return y
def process(f, nmodes=(16,32,64,128)):
    x,_=sf.read(f); t0=onset(x)
    f0=fundamental(x,t0); finf,g,tau=glide_fit(x,t0,f0)
    if g<=0.015: g=0.0
    xu=np.r_[np.zeros(t0),dewarp(x,t0,g,tau)] if g>0 else x
    _,M=analyze(xu)
    E=M[:,2]**2/(4*np.maximum(M[:,1],0.5))*aweight(M[:,0])**2
    order=np.argsort(E)[::-1]
    res={'file':os.path.basename(f),'t0':int(t0),'f0':float(finf),'glide_g':float(g),'glide_tau':float(tau),'n_all':int(len(M))}
    body=slice(t0+int(0.03*SR),None)
    def snr(y,s=slice(None)): r=x[s]-y[s]; return float(10*np.log10(np.sum(x[s]**2)/np.sum(r**2)))
    yall=synth_warped(M,len(x),t0,g,tau); res['snr_all']=snr(yall); res['snr_all_body']=snr(yall,body)
    sets={}
    for N in nmodes:
        Mn=M[np.sort(order[:N])]
        Mn=refit(xu,t0,Mn)
        y=synth_warped(Mn,len(x),t0,g,tau)
        res[f'snr_{N}']=snr(y); res[f'snr_{N}_body']=snr(y,body); sets[N]=(Mn,y)
    M64,y64=sets[64]
    r=x-y64
    nm=band_env_model(r,t0)
    yn=synth_noise(nm,len(x),t0)
    res['modes64']=M64.round(6).tolist(); res['noise_bands']=nm
    res['modes_all']=M.round(6).tolist()
    # transient (residual click) for variant B: first 20 ms of residual with 5 ms fade
    L=int(0.020*SR); fade=int(0.005*SR)
    click=r[t0:t0+L].copy(); click[-fade:]*=np.linspace(1,0,fade)
    yB=y64+yn
    yB[t0:t0+L]+= click - yn[t0:t0+L]*np.r_[np.ones(L-fade),np.linspace(1,0,fade)]
    return res, x, y64, y64+yn, yB, click
if __name__=='__main__':
    os.makedirs('ana',exist_ok=True)
    for f in sys.argv[1:]:
        base=os.path.basename(f)[:-4]
        if os.path.exists(f'ana/{base}.json'): continue
        res,x,y64,yA,yB,click=process(f)
        json.dump(res,open(f'ana/{base}.json','w'))
        for nm,s in (('modal64',y64),('A_modal+noise',yA),('B_modal+click+noise',yB)):
            sf.write(f'ana/{base}__{nm}.wav',s.astype(np.float32),SR,subtype='FLOAT')
        np.save(f'ana/{base}__click.npy',click.astype(np.float32))
        print(base,'g=%.2f'%res['glide_g'],' '.join('%s=%.1f'%(k,v) for k,v in res.items() if k.startswith('snr')),flush=True)
