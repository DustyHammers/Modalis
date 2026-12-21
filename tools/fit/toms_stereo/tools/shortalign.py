"""Tom redo (2026-12-20): one phase per short slot (T60 < 0.3 s) for all layers. Between layers the engine blends each
slot's amplitude but takes its phase from the nearer layer; short slots solved per layer had unrelated phases, so the
strike's level wobbled 2-3 dB between layers. A strike sets the modes' starting phases the same way at any force: each
short slot gets the energy-weighted mean phase over the layers, and each layer's short amplitudes are re-solved with
those phases (non-negative least squares against the recording's first 60 ms, long slots fixed).
Run after shortfix.py. Usage: shortalign.py MODEL_DIR WAV_DIR drums..."""
import sys, json, numpy as np, soundfile as sf
from scipy.optimize import nnls
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
import transient_fit as T
mdir,wdir=sys.argv[1],sys.argv[2]; info=json.load(open('layers_info.json')); N60=int(0.06*SR)
for d in sys.argv[3:]:
    path=f'{mdir}/{d}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L); pk={l['v']:l['peak_dbfs'] for l in info[d]['layers']}
    A=np.array([l['amp'] for l in L]); P=np.array([l['phase'] for l in L]); D=np.array([l['decay'] for l in L])
    short=np.all((6.91/np.maximum(D,1e-9)<0.3)|(A==0),axis=0)&np.any(A>0,axis=0)
    ph=np.angle(np.sum(A**2*np.exp(1j*P),axis=0)); rep=[]
    for i,l in enumerate(L):
        v=i+1; vel=1-i/(nl-1); g=10**(((pk[v]-pk[1])+30*(1-vel)**1.3)/20) if m.get('levels_kept') else 1.0
        x,_=sf.read(f'{wdir}/{d}_v{v}.wav'); t0=json.load(open(f'ana/{d}_v{v}.json'))['t0']; tgt=g*x[t0:t0+N60]
        json.dump(m,open('/tmp/sal.json','w')); e=ModalDrum('/tmp/sal.json',vel_range_db=0,use_click=False,noise_mix=0,variation=False); e.strike(vel)
        H=T.mode_traj(e,N60); Z=A[i]*np.exp(1j*P[i]); S=np.where(short&(A[i]>0))[0]; Lg=np.setdiff1d(np.where(A[i]>0)[0],S)
        YL=np.real(Z[Lg]@H[Lg]); wv=np.ones(N60); wv[:int(0.02*SR)]=2.0
        Bm=np.real(np.exp(1j*ph[S])[:,None]*H[S]).T*wv[:,None]
        lam=1e-3*np.mean(np.sum(Bm*Bm,0)); Ba=np.r_[Bm,np.sqrt(lam)*np.eye(len(S))]; ya=np.r_[(tgt-YL)*wv,np.zeros(len(S))]
        a,_=nnls(Ba,ya,maxiter=50*len(S))
        A[i,S]=np.maximum(a,1e-6*max(a.max(),1e-9)); P[i,S]=ph[S]
        y=YL+np.real(A[i,S]*np.exp(1j*ph[S])@H[S]); rep.append('v%d %.2f'%(v,np.sqrt(np.mean((tgt-y)**2)/np.mean(tgt**2))))
        l['amp']=A[i].tolist(); l['phase']=P[i].tolist()
    json.dump(m,open(path,'w')); print(mdir,d,'%d short slots, one phase each; 0-60 ms residual/recording'%short.sum(),' '.join(rep),flush=True)
