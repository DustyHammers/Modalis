"""Tom redo (2026-12-20): the modelled contact transient fitted JOINTLY over a drum's velocity layers. transient_fit.py
picks each layer's pulses and short modes on its own, so two neighbouring layers' transients are unrelated; the engine
blends them linearly between layers, and their sum lost up to 3-4 dB of attack energy midway (10" ladder, hit 3).
Here one set of atoms (Ricker contact pulses and short damped modes, the same candidates as transient_fit.py; the
modes' ESPRIT poles from every layer's click) is chosen by orthogonal matching pursuit on the total gain over the
layers (each layer's click normalised), and each layer gets its own amplitudes for every atom; a blend between layers
then morphs amplitudes on the same pulses. The noise burst stays per layer (the engine blends it in log).
No recorded audio is kept: the clicks are deleted. Usage: transient_joint.py MODEL.json [...]"""
import sys, os, json, numpy as np
sys.path.insert(0,'/home/claude/work/tomredo/fit')
import transient_fit as T
from transient_fit import ricker, mode_basis, esprit_poles, band_rms_frames, NFIT, BURST_BANDS, SR
from scipy.signal import butter, sosfilt, sosfiltfilt
NL=int(0.06*SR)
def omp_joint(groups,Y,wv,maxit=80):
    Yw=[y*wv for y in Y]; nrm=[max(float(y@y),1e-30) for y in Yw]
    Gw=[g*wv[:,None] for g in groups]; GGs=[np.linalg.inv(g.T@g+1e-12*np.eye(g.shape[1])) for g in Gw]
    sel=[]; R=[y.copy() for y in Yw]; e_prev=float(len(Y)); C=[np.zeros(0) for _ in Y]
    for it in range(maxit):
        best=None
        for j,g in enumerate(Gw):
            if j in sel: continue
            gain=sum(float((g.T@r)@GGs[j]@(g.T@r))/n for r,n in zip(R,nrm))
            if best is None or gain>best[0]: best=(gain,j)
        if best is None: break
        trial=sel+[best[1]]; M=np.column_stack([Gw[j] for j in trial]); MM=M.T@M; lam=1e-4*np.mean(np.diag(MM))
        Cn=[np.linalg.solve(MM+lam*np.eye(len(MM)),M.T@y) for y in Yw]
        e=sum(float(np.sum((y-M@c)**2))/n for y,c,n in zip(Yw,Cn,nrm))
        if e>e_prev*0.995 or any(np.max(np.abs(c))>3*np.max(np.abs(y))+1e-9 for c,y in zip(Cn,Y)): break
        sel=trial; C=Cn; R=[y-M@c for y,c in zip(Yw,Cn)]; e_prev=e
    return sel,C,e_prev/len(Y)
def burst_for(r,det,n):
    """the noise burst from what the pulses and modes leave (transient_fit.py's own burst fit and calibration)"""
    res=(r-det); res[NFIT:]=0; frame=44; nf=NFIT//frame
    er=np.minimum(band_rms_frames(res,frame,nf),band_rms_frames(np.r_[r[:NFIT],np.zeros(n-NFIT)][:n],frame,nf)); target=er
    burst=[]
    for b in range(len(BURST_BANDS)):
        e=target[b]; k=int(np.argmax(e)); pk=float(e[k])
        if pk<1e-7 or BURST_BANDS[b][0]<900: burst.append([0.0,0.001,6.91/0.01]); continue
        tail=e[k:]; okk=tail>pk*1e-3
        if okk.sum()>=3:
            tt=np.arange(len(tail))[okk]*frame/SR; sl=np.polyfit(tt,20*np.log10(tail[okk]/pk),1)[0]; d=float(np.clip(-sl/8.686,6.91/0.08,6.91/0.002))
        else: d=6.91/0.008
        burst.append([pk,float((k+0.5)*frame/SR),d])
    burst=np.array(burst)
    sos=[butter(2,[lo,min(hi,20000)],'band',fs=SR,output='sos') for lo,hi in BURST_BANDS]
    _rb=np.random.default_rng(0).standard_normal(1<<16); bn=[1/np.sqrt(np.mean(sosfilt(s_,_rb)[2000:]**2)) for s_ in sos]
    tgt=np.sqrt(np.mean(target**2,1)); pk0=burst[:,0].copy()
    for it in range(3):
        acc=np.zeros(len(BURST_BANDS))
        for seed in range(4):
            rng=np.random.default_rng(100+seed); t=np.arange(NFIT)/SR; y=np.zeros(NFIT)
            for (pk,tp,d),s_,b_ in zip(burst,sos,bn):
                env=np.where(t<tp,t/max(tp,1e-4),np.exp(-d*np.maximum(t-tp,0)))*pk; y+=sosfilt(s_,rng.standard_normal(NFIT))*b_*env
            acc+=np.mean(band_rms_frames(y,frame,nf)**2,1)
        got=np.sqrt(acc/4)
        burst[:,0]*=np.clip(np.where(got>1e-9,tgt/np.maximum(got,1e-12),1.0),0.05,4)**0.8
        burst[:,0]=np.minimum(burst[:,0],2.0*pk0)
    return burst.tolist()
def process(path):
    m=json.load(open(path)); L=m['layers']; nl=len(L); name=os.path.basename(path)[:-5]
    Y=[]
    for i,l in enumerate(L):
        if 'click' not in l: raise SystemExit(f'{name} v{i+1}: no click (already converted?)')
        c=np.array(l['click']); r=np.zeros(NL); r[:len(c)]=c; Y.append(r)
    wv=np.ones(NL); wv[NFIT:]=2.0
    groups=[]; info=[]
    for fp in np.geomspace(300,14000,16):
        for k in range(int(0.0002*SR),int(0.004*SR),2): groups.append(ricker(NL,k/SR,fp)[:,None]); info.append(('p',k/SR,fp))
    poles=[]
    for r in Y:
        for f,d in esprit_poles(r[:NFIT]):
            if not any(abs(f-f2)<0.01*f and abs(np.log(d/d2))<0.3 for f2,d2 in poles): poles.append((f,d))
    for f,d in poles: groups.append(mode_basis([(f,d)],NL)); info.append(('m',f,d))
    sel,C,e1=omp_joint(groups,Y,wv)
    # stage 2 (as transient_fit.py): the HF error left by the loud low atoms, fitted with HF atoms in the high-passed domain
    hp=butter(4,1000,'high',fs=SR,output='sos')
    det=[np.zeros(NL) for _ in Y]
    for i in range(nl):
        ci=0
        for j in sel: g=groups[j]; det[i]+=g@C[i][ci:ci+g.shape[1]]; ci+=g.shape[1]
    hi_idx=[j for j in range(len(groups)) if j not in sel and ((info[j][0]=='p' and info[j][2]>=1500) or (info[j][0]=='m' and info[j][1]>=1000))]
    selH,CH,e2=omp_joint([sosfiltfilt(hp,groups[j],axis=0) for j in hi_idx],[sosfiltfilt(hp,y-dd) for y,dd in zip(Y,det)],wv)
    allsel=sel+[hi_idx[j] for j in selH]; Call=[np.r_[C[i],CH[i]] if len(selH) else C[i] for i in range(nl)]
    n=int(0.1*SR); rep=[]
    for i,l in enumerate(L):
        pulses=[]; modes=[]; ci=0
        for j in allsel:
            kind=info[j]
            if kind[0]=='p': pulses.append([float(kind[1]),float(kind[2]),float(Call[i][ci])]); ci+=1
            else:
                a_,b_=Call[i][ci],Call[i][ci+1]; ci+=2; modes.append([float(kind[1]),float(kind[2]),float(np.hypot(a_,b_)),float(np.arctan2(-b_,a_))])
        t=np.arange(n)/SR; dd=np.zeros(n)
        for tc,fp,a in pulses: dd+=a*ricker(n,tc,fp)
        for f,d,a,p in modes: dd+=a*np.exp(-d*t)*np.cos(2*np.pi*f*t+p)
        rr=np.zeros(n); rr[:NL]=Y[i]
        l['transient']=dict(pulses=pulses,modes=modes,burst=burst_for(rr,dd,n)); l.pop('click',None)
    m['fix']=m.get('fix','')+' + contact transient modelled jointly over the layers (tools/transient_joint.py; no recorded audio)'
    json.dump(m,open(path,'w')); print(name,'%d shared atoms (%d pulses, %d modes); click error left %.2f / %.2f (HF)'%(len(allsel),sum(info[j][0]=='p' for j in allsel),sum(info[j][0]=='m' for j in allsel),e1,e2),flush=True)
if __name__=='__main__':
    for p in sys.argv[1:]: process(p)
