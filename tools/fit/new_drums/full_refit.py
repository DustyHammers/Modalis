"""Tom redo (2026-12-21): refit all head tones of a tom from its recordings, per layer.
Below FCUT: the main note's glide is fitted per layer (f_inf (1 + g e^{-t/tau}), tau up to 1.5 s), the layer is
de-warped by it, poles found by ESPRIT on the de-warped mono wav and amplitudes by least squares on the de-warped,
low-passed L and R wavs; these tones glide with the main note (glide weight 1), as the engine plays them.
From FCUT up: as hf_refit.py (raw recording, no glide).
Poles are matched across layers into the 128 head slots (high: as many as the model had above FCUT; low: the rest),
one stereo image per slot (rank 1 over the layers), recorded layer levels as levels.py. Each layer's glide_g/tau are
replaced by the fitted ones. Everything else (noise, attack, rim articulation) is left for the later steps.
Usage: full_refit.py IN_MODEL OUT_MODEL DRUM"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/newdrums/fit')
from modal import find_poles, SR, warp_times
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.optimize import least_squares
from scipy.ndimage import uniform_filter1d
FCUT=1000.0; NHEAD=128
src,dst,drum=sys.argv[1:4]
m=json.load(open(src)); L=m['layers']; nl=len(L); f_main=float(m['f0'])
info=json.load(open('/home/claude/work/newdrums/layers_info.json'))[drum]['layers']; pk={q['v']:q['peak_dbfs'] for q in info}
g_lvl=np.array([10**(((pk[i+1]-pk[1])-(-30*(1-(1-i/(nl-1)))**1.3))/20) for i in range(nl)])
W='/home/claude/work/newdrums'
def load(ch,v):
    x,_=sf.read(f'{W}/wav{ch}/{drum}_v{v}.wav'); return x
def t0_of(v): return json.load(open(f'{W}/ana/{drum}_v{v}.json'))['t0']
def settled(x,t0,f0):
    s=x[t0+int(0.6*SR):t0+int(1.8*SR)]; N=1<<19; S=np.abs(np.fft.rfft(s*np.hanning(len(s)),N)); f=np.fft.rfftfreq(N,1/SR)
    b=(f>f0*0.94)&(f<f0*1.06); return f[b][np.argmax(S[b])]
def glide_fit(x,t0,f0):
    fs_=settled(x,t0,f0)        # the settled pitch, measured late in the ring; only the glide's size and speed are fitted
    sos=butter(3,[f0*0.8,f0*1.4],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,x[t0:t0+int(2.0*SR)]))
    inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi),int(2*SR/f0)); env=20*np.log10(np.abs(a[1:])/np.abs(a).max()+1e-12)
    t=np.arange(len(inst))/SR; i0=int(0.006*SR); w=(env[i0:]>-40).astype(float); tt=t[i0:]; ff=inst[i0:]
    r=least_squares(lambda p: w*(fs_*(1+p[0]*np.exp(-tt/p[1]))-ff),[0.05,0.1],bounds=([0.0,0.005],[1.0,1.0]))
    return (fs_,)+tuple(r.x)
def dewarp(x,t0,g,tau):
    y=x[t0:]; pos=warp_times(len(y),g,tau) if g>0 else np.arange(len(y),dtype=float)
    return np.interp(pos,np.arange(len(y)),y)
def ls(xs,P,n,skip):
    t=np.arange(n)/SR; B=np.empty((n,2*len(P)))
    for k,(f,d) in enumerate(P):
        e=np.exp(-d*t); B[:,2*k]=e*np.cos(2*np.pi*f*t); B[:,2*k+1]=e*np.sin(2*np.pi*f*t)
    c=np.linalg.lstsq(B,xs[skip:skip+n],rcond=None)[0]; z=c[0::2]-1j*c[1::2]
    dt=skip/SR; return z*np.exp(P[:,1]*dt)*np.exp(-2j*np.pi*P[:,0]*dt)
lp=butter(6,1.1*FCUT,'low',fs=SR,output='sos'); hp=butter(6,0.9*FCUT,'high',fs=SR,output='sos')
F=np.array([l['freq'] for l in L]); n_high=sum(1 for k in range(NHEAD) if np.all(F[:,k]>FCUT)); n_low=NHEAD-n_high
glides=[]; sigs={}
for i in range(nl):
    v=i+1; t0=t0_of(v); xm,_=sf.read(f'{W}/wav/{drum}_v{v}.wav')
    finf,g,tau=glide_fit(xm,t0,f_main)
    if __import__('os').environ.get('NOGLIDE'): g=0.0   # new drums: the snare doesn't bend (measured); no glide fitted
    if i>0: g=min(g,1.3*glides[0][1])     # the engine caps every layer's glide at 1.3x the hardest layer's
    glides.append((finf,g,tau))
    for ch in ('M','L','R'):
        x=xm if ch=='M' else load(ch,v)
        sigs[(ch,i,'lo')]=dewarp(sosfiltfilt(lp,x),t0,g,tau); sigs[(ch,i,'hi')]=sosfiltfilt(hp,x)[t0:]
print(drum,'main glide per layer (f_inf Hz, start st, tau ms):',' '.join('%.1f/%.2f/%.0f'%(a,12*np.log2(1+b),1000*c) for a,b,c in glides),flush=True)
SKIP=int(0.003*SR)
def cands_for(band,fmin,fmax,maxdur):
    out=[]; poles={}
    for i in range(nl):
        xs=sigs[('M',i,band)]; P=find_poles(np.r_[np.zeros(1),xs],1,1+SKIP,fmin=fmin,fmax=fmax,maxdur=maxdur); P=P[np.argsort(P[:,0])]
        keep=[]
        for f,d in P:
            if keep and abs(f-keep[-1][0])<0.15: continue
            keep.append([f,d])
        P=np.array(keep); poles[i]=P
        n=min(len(xs)-SKIP-10,int(maxdur*SR)); z=ls(xs,P,n,SKIP); dd=np.maximum(P[:,1],0.3)
        E=np.abs(z)**2/(4*dd); El=E*np.exp(-2*dd*0.15)
        for (f,d),e in zip(P,np.maximum(E/E.max(),El/El.max())): out.append((e,i,f,d))
    return out,poles
def cluster(cands,nmax,tol):
    cands.sort(reverse=True); cl=[]
    for e,i,f,d in cands:
        if e<10**(-55/10): break
        for c in cl:
            if i not in c['m'] and abs(f/c['f']-1)<tol: c['m'][i]=(f,d); c['e']=max(c['e'],e); break
        else: cl.append({'f':f,'m':{i:(f,d)},'e':e})
    cl.sort(key=lambda c:-c['e']); cl=cl[:nmax]; cl.sort(key=lambda c:c['f']); return cl
lo_c,_=cands_for('lo',min(40.0,0.75*f_main),FCUT,1.8); hi_c,_=cands_for('hi',FCUT,12000.0,1.2)
CL=cluster(lo_c,n_low,0.004)+cluster(hi_c,n_high,0.004); K=len(CL)
print('slots: low %d of %d, high %d of %d'%(sum(c['f']<=FCUT for c in CL),n_low,sum(c['f']>FCUT for c in CL),n_high),flush=True)
newF=np.zeros((nl,K)); newD=np.zeros((nl,K)); on=np.zeros((nl,K),bool)
for j,c in enumerate(CL):
    fm=np.mean([a[0] for a in c['m'].values()]); dm=np.mean([a[1] for a in c['m'].values()])
    for i in range(nl):
        if i in c['m']: newF[i,j],newD[i,j]=c['m'][i]; on[i,j]=True
        else: newF[i,j],newD[i,j]=fm,dm
Z={'L':np.zeros((nl,K),complex),'R':np.zeros((nl,K),complex)}
for ch in 'LR':
    for i in range(nl):
        for band,dur in (('lo',1.8),('hi',1.2)):
            idx=np.where(on[i]&((newF[i]<=FCUT) if band=='lo' else (newF[i]>FCUT)))[0]
            if not len(idx): continue
            xs=sigs[(ch,i,band)]; n=min(len(xs)-SKIP-10,int(dur*SR))
            Z[ch][i,idx]=ls(xs,np.c_[newF[i,idx],newD[i,idx]],n,SKIP)
uL=[[1.0,0.0]]*len(m['stereo']['uL']); uR=[[1.0,0.0]]*len(m['stereo']['uR']); uL=list(m['stereo']['uL']); uR=list(m['stereo']['uR'])
for j in range(NHEAD):
    for l in L:
        if j>=K: l['amp'][j]=0.0
    if j>=K: continue
    X=np.c_[Z['L'][:,j],Z['R'][:,j]]; _,_,Vh=np.linalg.svd(X,full_matrices=False); u=Vh[0]*np.sqrt(2); u=u*np.exp(-1j*np.angle(u[0]+u[1]))
    s=X@u.conj()/2; uL[j]=[float(u[0].real),float(u[0].imag)]; uR[j]=[float(u[1].real),float(u[1].imag)]
    for i,l in enumerate(L):
        l['freq'][j]=float(newF[i,j]); l['decay'][j]=float(newD[i,j]); l['glide_w'][j]=1.0 if newF[i,j]<=FCUT else 0.0
        l['amp'][j]=float(abs(s[i])*g_lvl[i]); l['phase'][j]=float(np.angle(s[i]))
m['stereo']['uL']=uL; m['stereo']['uR']=uR
for l,(finf,g,tau) in zip(L,glides): l['glide_g']=float(g); l['glide_tau']=float(tau); l['glide_g2']=0.0
m['articulations']['head']['layers']=json.loads(json.dumps(L))
m['fix']=m.get('fix','')+' + all head tones refitted per layer (tools/full_refit.py)'
json.dump(m,open(dst,'w')); print('written',dst)
