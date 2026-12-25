"""Tom redo, high partials refit (2026-12-21). Round 5 fitted every partial on the recording de-warped by the main
note's glide, so partials above 1 kHz, which don't glide in the recordings, came out as clusters of fixed partials
standing in for an un-glide; heard as a springy "boing". This refits the head slots above 1 kHz from the raw
recording (no de-warp, glide weight 0): poles per layer by ESPRIT on the mono layer wav, matched across layers into
slots, complex amplitudes per channel by least squares on the high-passed L and R wavs, one stereo image per slot
(rank 1 over the layers, as make_stereo.py), recorded layer levels as levels.py.
Usage: hf_refit.py IN_MODEL OUT_MODEL DRUM"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from modal import find_poles, SR
from scipy.signal import butter, sosfiltfilt
FCUT=1000.0; NHEAD=128
src,dst,drum=sys.argv[1:4]
m=json.load(open(src)); L=m['layers']; nl=len(L)
info=json.load(open('/home/claude/work/tomredo/layers_info.json'))[drum]['layers']; pk={q['v']:q['peak_dbfs'] for q in info}
hp=butter(6,0.9*FCUT,'high',fs=SR,output='sos')
# head slots that sit above the cut in every layer: these get the new partials
F=np.array([l['freq'] for l in L]); slots=[k for k in range(NHEAD) if np.all(F[:,k]>FCUT)]
print(drum,'high head slots available',len(slots))
poles=[]
for i in range(nl):
    v=i+1; x,_=sf.read(f'/home/claude/work/tomredo/wav/{drum}_v{v}.wav'); t0=json.load(open(f'/home/claude/work/tomredo/ana/{drum}_v{v}.json'))['t0']
    P=find_poles(x,t0,t0+int(0.003*SR),fmin=FCUT,fmax=12000,maxdur=1.2); P=P[np.argsort(P[:,0])]
    keep=[]
    for f,d in P:
        if keep and abs(f-keep[-1][0])<0.15: continue
        keep.append([f,d])
    poles.append(np.array(keep))
# per layer amplitudes (mono, to rank the poles), then match poles across layers into clusters
def ls(xh,t0,P,n):
    t=np.arange(n)/SR; s0=t0+int(0.003*SR); B=np.empty((n,2*len(P)))
    for k,(f,d) in enumerate(P):
        e=np.exp(-d*t); B[:,2*k]=e*np.cos(2*np.pi*f*t); B[:,2*k+1]=e*np.sin(2*np.pi*f*t)
    c=np.linalg.lstsq(B,xh[s0:s0+n],rcond=None)[0]; z=c[0::2]-1j*c[1::2]      # A cos(wt+ph) = Re(z e^{iwt}), z=A e^{i ph}
    dt=(s0-t0)/SR; return z*np.exp(P[:,1]*dt)*np.exp(-2j*np.pi*P[:,0]*dt)    # referred to the onset
cands=[]
for i in range(nl):
    v=i+1; x,_=sf.read(f'/home/claude/work/tomredo/wav/{drum}_v{v}.wav'); t0=json.load(open(f'/home/claude/work/tomredo/ana/{drum}_v{v}.json'))['t0']
    n=min(len(x)-t0-200,int(1.0*SR)); z=ls(sosfiltfilt(hp,x),t0,poles[i],n); dd=np.maximum(poles[i][:,1],0.5)
    E=np.abs(z)**2/(4*dd); El=E*np.exp(-2*dd*0.15)      # whole ring, and what is left after 150 ms (the audible late ring)
    for (f,d),e in zip(poles[i],np.maximum(E/E.max(),El/El.max())): cands.append((e,i,f,d))
cands.sort(reverse=True); clusters=[]
for e,i,f,d in cands:
    if e<10**(-50/10): break
    for c in clusters:
        if i not in c['m'] and abs(f/c['f']-1)<0.004: c['m'][i]=(f,d); c['e']=max(c['e'],e); break
    else: clusters.append({'f':f,'m':{i:(f,d)},'e':e})
clusters.sort(key=lambda c:-c['e']); clusters=clusters[:len(slots)]; clusters.sort(key=lambda c:c['f'])
print('poles per layer',[len(p) for p in poles],'clusters kept',len(clusters))
# each slot's frequency and decay per layer (a layer without that pole: the cluster's mean, amplitude 0)
newF=np.zeros((nl,len(clusters))); newD=np.zeros((nl,len(clusters))); on=np.zeros((nl,len(clusters)),bool)
for j,c in enumerate(clusters):
    fm=np.mean([fd[0] for fd in c['m'].values()]); dm=np.mean([fd[1] for fd in c['m'].values()])
    for i in range(nl):
        if i in c['m']: newF[i,j],newD[i,j]=c['m'][i]; on[i,j]=True
        else: newF[i,j],newD[i,j]=fm,dm
# complex amplitudes per channel, per layer, on the high-passed L and R wavs
Z={}
for ch in 'LR':
    Z[ch]=np.zeros((nl,len(clusters)),complex)
    for i in range(nl):
        v=i+1; x,_=sf.read(f'/home/claude/work/tomredo/wav{ch}/{drum}_v{v}.wav'); t0=json.load(open(f'/home/claude/work/tomredo/ana/{drum}_v{v}.json'))['t0']
        n=min(len(x)-t0-200,int(1.0*SR)); idx=np.where(on[i])[0]
        Z[ch][i,idx]=ls(sosfiltfilt(hp,x),t0,np.c_[newF[i,idx],newD[i,idx]],n)
# recorded layer levels (levels.py): gain per layer so the engine at its default range gives the recorded step
g=np.array([10**(((pk[i+1]-pk[1])-(-30*(1-(1-i/(nl-1)))**1.3))/20) for i in range(nl)])
# one stereo image per slot (rank 1 over the layers), as make_stereo.py
uL=m['stereo']['uL']; uR=m['stereo']['uR']; ret=[]
for j,k in enumerate(slots):
    if j>=len(clusters):
        for l in L: l['amp'][k]=0.0
        continue
    X=np.c_[Z['L'][:,j],Z['R'][:,j]]; _,_,Vh=np.linalg.svd(X,full_matrices=False); u=Vh[0]*np.sqrt(2); u=u*np.exp(-1j*np.angle(u[0]+u[1]))
    s=X@u.conj()/2; ret.append((np.sum(np.abs(np.outer(s,u))**2),np.sum(np.abs(X)**2)))
    uL[k]=[float(u[0].real),float(u[0].imag)]; uR[k]=[float(u[1].real),float(u[1].imag)]
    for i,l in enumerate(L):
        l['freq'][k]=float(newF[i,j]); l['decay'][k]=float(newD[i,j]); l['glide_w'][k]=0.0
        l['amp'][k]=float(abs(s[i])*g[i]); l['phase'][k]=float(np.angle(s[i]))
print('stereo image keeps %.0f%% of the fitted L+R energy'%(100*sum(a for a,b in ret)/sum(b for a,b in ret)))
m['articulations']['head']['layers']=json.loads(json.dumps(L))
m['fix']=m.get('fix','')+' + head partials above 1 kHz refitted from the raw recording (tools/hf_refit.py)'
json.dump(m,open(dst,'w')); print('written',dst)
