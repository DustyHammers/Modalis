"""Replace each layer's recorded 20 ms click with a modelled contact transient (no recorded audio):
contact pulses (Hann) + short damped modes (subband ESPRIT) + a one-third-octave noise burst.
Where the bank itself makes an early burst that the old click cancelled, the bank's short slots
(T60 < 0.25 s) are re-solved from the onset first (long slots untouched)."""
import sys,os,json,numpy as np,soundfile as sf; sys.path.insert(0,'/home/claude/work/newdrums/fit')
import engine as E
from engine import ModalDrum, SR, BURST_BANDS
from modal import esprit, onset
from scipy.signal import butter,sosfilt,sosfiltfilt,firwin,fftconvolve,lfilter
TMP=f'/tmp/tf_{os.getpid()}.json'
N20=int(0.020*SR); FADE=int(0.005*SR); NFIT=N20
MBANDS=[(80,250),(250,600),(600,1200),(1200,2200),(2200,3800),(3800,6000),(6000,9000),(9000,13000),(13000,19000)]
REL_BANDS=[butter(3,b,'band',fs=SR,output='sos') for b in ((40,250),(250,1000),(1000,4000),(4000,16000))]
AN=[butter(4,[lo,min(hi,20000)],'band',fs=SR,output='sos') for lo,hi in BURST_BANDS]
def Wt(t,l): return sum(g*ta*(1-np.exp(-t/ta)) for g,ta in ((l['glide_g'],l.get('glide_tau',0.05)),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))) if g>0)
def ricker(n,tc,fp):
    t=np.arange(n)/SR-tc; u=(np.pi*fp*t)**2; return (1-2*u)*np.exp(-u)
def hann(n,t0,wd):
    t=np.arange(n)/SR-t0; y=np.zeros(n); m=(t>=0)&(t<wd); y[m]=0.5*(1-np.cos(2*np.pi*t[m]/wd)); return y
def mode_basis(P,n):
    t=np.arange(n)/SR; B=np.empty((n,2*len(P)))
    for k,(f,d) in enumerate(P): e=np.exp(-d*t); B[:,2*k]=e*np.cos(2*np.pi*f*t); B[:,2*k+1]=e*np.sin(2*np.pi*f*t)
    return B
def esprit_poles(seg):
    poles=[]
    for lo,hi in MBANDS:
        fc=(lo+hi)/2; bw=hi-lo; n=np.arange(len(seg)); dec=max(1,int(SR/(2.5*bw*1.6)))
        h=firwin(129,min(0.99,(bw/2*1.2)/(SR/2))); z=fftconvolve(seg*np.exp(-2j*np.pi*fc*n/SR),h,'same')[::dec]
        if len(z)<24: continue
        p=esprit(z,L=len(z)//2,thr_db=-35,maxorder=8); fsd=SR/dec
        for q in p:
            f=fc+np.angle(q)*fsd/(2*np.pi); d=-np.log(abs(q))*fsd
            if lo<=f<hi and 6.91/0.15<d<6.91/0.002: poles.append((f,d))
    return poles
def band_rms_frames(y,frame=44,nf=None):
    nf=nf or len(y)//frame
    return np.array([[np.sqrt(np.mean(sosfiltfilt(s,y)[k*frame:(k+1)*frame]**2)) for k in range(nf)] for s in AN])
def fit_transient(r,noise_e):
    """r: the click (n samples from the strike, zero after its 20 ms window).
    Deterministic part by orthogonal matching pursuit over Ricker contact pulses and short damped modes
    (ESPRIT poles), fitted over 0-60 ms against the click (zero after 20 ms), so error only ever falls."""
    n=len(r); NL=int(0.06*SR); tgt=r[:NL].copy(); wv=np.ones(NL); wv[NFIT:]=2.0
    groups=[]; info=[]
    for fp in np.geomspace(300,14000,16):
        for k in range(int(0.0002*SR),int(0.004*SR),2):
            groups.append(ricker(NL,k/SR,fp)[:,None]); info.append(('p',k/SR,fp))
    for f,d in esprit_poles(r[:NFIT]):
        groups.append(mode_basis([(f,d)],NL)); info.append(('m',f,d))
    def omp(groups,y,maxit=60):
        Gw=[g*wv[:,None] for g in groups]; GGs=[g.T@g for g in Gw]; yw=y*wv; sel=[]; res=yw.copy(); e_prev=yw@yw; coef=np.zeros(0)
        for it in range(maxit):
            best=None
            for j,g in enumerate(Gw):
                if j in sel: continue
                gr=g.T@res; gain=float(gr@np.linalg.solve(GGs[j]+1e-12*np.eye(len(gr)),gr))
                if best is None or gain>best[0]: best=(gain,j)
            if best is None: break
            trial=sel+[best[1]]; M=np.column_stack([Gw[j] for j in trial])
            lam=1e-4*np.mean(np.sum(M*M,0)); c=np.linalg.solve(M.T@M+lam*np.eye(M.shape[1]),M.T@yw); e=np.sum((yw-M@c)**2)
            if e>e_prev*0.995 or np.max(np.abs(c))>3*np.max(np.abs(y))+1e-9: break
            sel=trial; coef=c; res=yw-M@c; e_prev=e
        return sel,coef
    WH=float(os.environ.get('WHITE','0'))
    if WH>0:
        # new drums: fit in a domain whitened by the click's own spectrum (each one-third octave's error counts by its
        # share of the click, at most WH dB of boost), so a dark click doesn't get a bright attack
        NF=2*NL; fr_=np.fft.rfftfreq(NF,1/SR); Sx=np.abs(np.fft.rfft(tgt,NF))**2; env=np.empty_like(Sx)
        for k_,f_ in enumerate(fr_):
            b_=(fr_>=f_/2**(1/6))&(fr_<=f_*2**(1/6)); env[k_]=np.mean(Sx[b_]) if b_.any() else Sx[k_]
        env=np.sqrt(np.maximum(env,env.max()*10**(-WH/10))); Wf=env.max()/env
        def wfilt(a):
            A_=np.fft.rfft(a,NF,axis=0); return np.fft.irfft(A_*(Wf[:,None] if A_.ndim==2 else Wf),NF,axis=0)[:NL]
        groups_w=[wfilt(g) for g in groups]; tgt_w=wfilt(tgt)
        sel_,c_=omp(groups_w,tgt_w); sel=list(sel_); coef=c_
        keep_idx=None
    elif os.environ.get('NOPULSE'): keep_idx=[j for j,k in enumerate(info) if k[0]=='m']
    else: keep_idx=list(range(len(groups)))
    if WH>0: pass
    elif os.environ.get('TRMODE','single')=='single':
        selS,cS=omp([groups[j] for j in keep_idx],tgt); sel=[keep_idx[j] for j in selS]; coef=cS
        # stage 2: quiet highs. Loud low atoms leak a little HF; fit that HF error with HF atoms (high-passed domain)
        if os.environ.get('HFSTAGE','1')=='1':
            det_=np.zeros(NL); ci_=0
            for j in sel:
                g=groups[j]; det_+=g@coef[ci_:ci_+g.shape[1]]; ci_+=g.shape[1]
            hp=butter(4,1000,'high',fs=SR,output='sos')
            hi_idx=[j for j in keep_idx if j not in sel and ((info[j][0]=='p' and info[j][2]>=1500) or (info[j][0]=='m' and info[j][1]>=1000))]
            selH,cH=omp([sosfiltfilt(hp,groups[j],axis=0) for j in hi_idx],sosfiltfilt(hp,tgt-det_))
            sel=sel+[hi_idx[j] for j in selH]; coef=np.r_[coef,cH] if len(cH) else coef
    else:
        SPLIT=1200.0
        lp=butter(4,SPLIT,'low',fs=SR,output='sos'); hp=butter(4,SPLIT,'high',fs=SR,output='sos')
        lo_idx=[j for j in keep_idx if (info[j][0]=='m' and info[j][1]<SPLIT)]
        hi_idx=[j for j in keep_idx if (info[j][0]=='p' and info[j][2]>=1500) or (info[j][0]=='m' and info[j][1]>=SPLIT)]
        selL,cL=omp([sosfiltfilt(lp,groups[j],axis=0) for j in lo_idx],sosfiltfilt(lp,tgt))
        selH,cH=omp([sosfiltfilt(hp,groups[j],axis=0) for j in hi_idx],sosfiltfilt(hp,tgt))
        sel=[lo_idx[j] for j in selL]+[hi_idx[j] for j in selH]; coef=np.r_[cL,cH] if (len(cL) or len(cH)) else np.zeros(0)
    HFW=float(os.environ.get('HFW','0'))
    if HFW>0 and len(sel) and WH<=0:
        # new drums: re-solve the chosen atoms' coefficients with the error above 5 kHz weighted HFW times more
        # (the stick's top end is tiny next to its body, so a plain fit lets low atoms spill hiss above the click)
        hp5=butter(4,5000,'high',fs=SR,output='sos'); M=np.column_stack([groups[j] for j in sel])
        Mw=np.r_[M*wv[:,None],HFW*sosfiltfilt(hp5,M,axis=0)]; yw=np.r_[tgt*wv,HFW*sosfiltfilt(hp5,tgt)]
        lam=1e-4*np.mean(np.sum(Mw*Mw,0)); coef=np.linalg.solve(Mw.T@Mw+lam*np.eye(Mw.shape[1]),Mw.T@yw)
    pulses=[]; modes=[]; ci=0
    for j in sel:
        kind=info[j]
        if kind[0]=='p': pulses.append([float(kind[1]),float(kind[2]),float(coef[ci])]); ci+=1
        else:
            a_,b_=coef[ci],coef[ci+1]; ci+=2
            modes.append([float(kind[1]),float(kind[2]),float(np.hypot(a_,b_)),float(np.arctan2(-b_,a_))])
    det=sum(a*ricker(n,tc,fp) for tc,fp,a in pulses) if pulses else np.zeros(n)
    if modes:
        t=np.arange(n)/SR; det=det+sum(a*np.exp(-d*t)*np.cos(2*np.pi*f*t+p) for f,d,a,p in modes)
    res=(r-det); res[NFIT:]=0
    frame=44; nf=NFIT//frame
    er=np.minimum(band_rms_frames(res,frame,nf),band_rms_frames(np.r_[r[:NFIT],np.zeros(n-NFIT)][:n],frame,nf)); target=np.sqrt(np.maximum(er**2-noise_e[:,:nf]**2,0))
    burst=[]
    for b in range(len(BURST_BANDS)):
        e=target[b]; k=int(np.argmax(e)); pk=float(e[k])
        # narrow low bands can't form a noise burst in 20 ms: modes/pulses carry them
        if pk<1e-7 or BURST_BANDS[b][0]<900: burst.append([0.0,0.001,6.91/0.01]); continue
        tail=e[k:]; okk=tail>pk*1e-3
        if okk.sum()>=3:
            tt=np.arange(len(tail))[okk]*frame/SR; sl=np.polyfit(tt,20*np.log10(tail[okk]/pk),1)[0]; d=float(np.clip(-sl/8.686,6.91/0.08,6.91/0.002))
        else: d=6.91/0.008
        burst.append([pk,float((k+0.5)*frame/SR),d])
    burst=np.array(burst)
    # calibrate burst levels through the engine's own burst filters (their skirts overlap)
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
    return dict(pulses=pulses,modes=modes,burst=burst.tolist())
def layer_lists(m):
    if 'articulations' in m: return [(a,m['articulations'][a]['source'],m['articulations'][a]['layers']) for a in m['articulations']]
    return [('head',None,m['layers'])]
def mode_traj(e,n):
    """per-mode complex trajectories of the engine's bank after a strike (unit initial state), exactly as render() runs it"""
    e.z=np.ones(len(e.F),complex); H=np.empty((len(e.F),n),complex); k=0
    while k<n:
        b=min(E.BLK,n-k); gam=e.gam+e.gam2 if e.gam2 else e.gam
        e.gam*=np.exp(-b/(e.tau*SR))
        if e.gam2: e.gam2*=np.exp(-b/(e.tau2*SR))
        if e.gw is not None: p=np.exp((-e.D*e._dmul(e.F)*e.sf+2j*np.pi*e.F*e.tune*e.sf*e.tubefac*(1+gam*e.gw))/SR)
        else: p=np.exp((-e.D*e._dmul(e.F)+2j*np.pi*e.F*e.tune*(1+gam))/SR)
        zb=e.z[:,None]*p[:,None]**np.arange(1,b+1)[None,:]; H[:,k:k+b]=zb; e.z=zb[:,-1]; k+=b
    return H
def process(path,refit=True):
    """Target = bank + the layer's recorded click (exactly the approved sound, noise layer aside). Where the click mostly
    cancels a burst the bank's short slots make at the onset, those slots (T60 < 0.3 s) are re-solved against that target
    first (long slots untouched); the modelled transient then replaces what is left."""
    global TMP; TMP=f'/tmp/tf_{os.getpid()}.json'
    m=json.load(open(path)); name=os.path.basename(path)[:-5]; rep=[]
    for art,src,L in layer_lists(m):
        nl=len(L)
        for i,l in enumerate(L):
            if 'click' not in l: raise SystemExit(f'{name} {art} v{i+1}: no recorded click to model (already converted?)')
            vel=1-i/(nl-1) if nl>1 else 1.0; n=int(0.3*SR)
            json.dump(m,open(TMP,'w'))
            e=ModalDrum(TMP,vel_range_db=0,use_click=False,noise_mix=0); e.strike(vel,art=art); H=mode_traj(e,n)
            A=np.array(l['amp']); P=np.array(l['phase']); D=np.array(l['decay'])
            Z=A*np.exp(1j*P); bank_old=np.real(Z@H)
            c=np.array(l['click']); T=bank_old.copy(); T[:len(c)]+=c
            r=np.zeros(n); r[:len(c)]=c; note=''
            S=np.where((A>0)&(6.91/np.maximum(D,1e-9)<0.3))[0]
            if refit and len(S):
                Lg=np.setdiff1d(np.where(A>0)[0],S); YL=np.real(Z[Lg]@H[Lg])
                Bm=np.concatenate([np.real(H[S]).T,-np.imag(H[S]).T],1)
                lam=1e-4*np.mean(np.sum(Bm*Bm,0)); cc=np.linalg.solve(Bm.T@Bm+lam*np.eye(Bm.shape[1]),Bm.T@(T-YL))
                Zs=cc[:len(S)]+1j*cc[len(S):]; Z2=Z.copy(); Z2[S]=Zs; bank_new=np.real(Z2@H)
                r2=T-bank_new; n60=int(0.06*SR)
                gain_c=np.sum(r2[:n60]**2)/max(np.sum(c**2),1e-20)
                body=10*np.log10(np.sum((bank_new-bank_old)[n60:]**2)/max(np.sum(bank_old[n60:]**2),1e-20))
                if gain_c<0.8 and body<-26:
                    cand=[('keep',Z,r),('refit',Z2,r2)]
                else: cand=[('keep',Z,r)]
            else: cand=[('keep',Z,r)]
            best=None
            for tag,Zc,rc in cand:
                rr=np.zeros(int(0.1*SR)); rr[:int(0.06*SR)]=rc[:int(0.06*SR)]
                trc=fit_transient(rr,np.zeros((len(BURST_BANDS),NFIT//44)))
                tt=np.arange(n)/SR; det=np.zeros(n)
                for tc,fp,a in trc['pulses']: det+=a*ricker(n,tc,fp)
                for f,d,a,p_ in trc['modes']: det+=a*np.exp(-d*tt)*np.cos(2*np.pi*f*tt+p_)
                Y=np.real(Zc@H)+det; err=0.0
                for sb in REL_BANDS:
                    eb=sosfiltfilt(sb,T-Y); tb=sosfiltfilt(sb,T); err+=np.sum(eb**2)/max(np.sum(tb**2),1e-20)
                if best is None or err<best[0]: best=(err,tag,Zc,trc)
            _,tag,Zc,tr=best
            if tag=='refit':
                l['amp']=np.abs(Zc).tolist(); l['phase']=np.angle(Zc).tolist(); note=f' (bank short slots re-solved: body change {body:.0f} dB)'
            l['transient']=tr; l.pop('click',None)
            rep.append(f'{art} v{i+1}: {len(tr["pulses"])} pulses, {len(tr["modes"])} modes{note}')
            continue
            rr=np.zeros(int(0.1*SR)); rr[:int(0.06*SR)]=r[:int(0.06*SR)]
            tr=fit_transient(rr,np.zeros((len(BURST_BANDS),NFIT//44)))
            l['transient']=tr; l.pop('click',None)
            rep.append(f'{art} v{i+1}: {len(tr["pulses"])} pulses, {len(tr["modes"])} modes{note}')
    if 'articulations' in m: m['layers']=m['articulations']['head']['layers']
    m['fix']=m.get('fix','')+' + recorded click replaced by modelled contact transient (pulses + modes + noise burst)'
    json.dump(m,open(path,'w')); print(name); print('\n'.join('   '+x for x in rep),flush=True)
if __name__=='__main__':
    rf='--norefit' not in sys.argv
    for p in sys.argv[1:]:
        if not p.startswith('--'): process(p,refit=rf)
