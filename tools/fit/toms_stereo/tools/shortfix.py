"""Tom redo (2026-12-20): the short slots (T60 < 0.3 s) re-solved against the recording's first 60 ms, long slots
fixed, through the engine's own mode trajectories (glide included). Where the bank overshot the recording at the strike
(10" v3: modes alone 7 dB over the recording in 0-10 ms), the modelled transient was fitted to cancel it, and between
velocity layers that cancellation broke (the attack's level wandered by 3-4 dB). After this the bank alone matches the
strike and the transient only adds what is missing. Usage: shortfix.py MODEL_DIR WAV_DIR drums..."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
import transient_fit as T
mdir,wdir=sys.argv[1],sys.argv[2]; info=json.load(open('layers_info.json')); N60=int(0.06*SR)
for d in sys.argv[3:]:
    path=f'{mdir}/{d}.json'; m=json.load(open(path)); nl=len(m['layers']); pk={l['v']:l['peak_dbfs'] for l in info[d]['layers']}; rep=[]
    for i,l in enumerate(m['layers']):
        v=i+1; vel=1-i/(nl-1); g=10**(((pk[v]-pk[1])+30*(1-vel)**1.3)/20) if m.get('levels_kept') else 1.0
        x,_=sf.read(f'{wdir}/{d}_v{v}.wav'); t0=json.load(open(f'ana/{d}_v{v}.json'))['t0']; tgt=g*x[t0:t0+N60]
        json.dump(m,open('/tmp/sfx.json','w')); e=ModalDrum('/tmp/sfx.json',vel_range_db=0,use_click=False,noise_mix=0,variation=False); e.strike(vel)
        H=T.mode_traj(e,N60); A=np.array(l['amp']); P=np.array(l['phase']); D=np.array(l['decay']); Z=A*np.exp(1j*P)
        before=np.real(Z@H)
        S=np.where((A>0)&(6.91/np.maximum(D,1e-9)<0.3))[0]; Lg=np.setdiff1d(np.where(A>0)[0],S)
        if len(S):
            YL=np.real(Z[Lg]@H[Lg]); wv=np.ones(N60); wv[:int(0.02*SR)]=2.0
            Bm=np.concatenate([np.real(H[S]).T,-np.imag(H[S]).T],1)*wv[:,None]
            lam=1e-3*np.mean(np.sum(Bm*Bm,0)); cc=np.linalg.solve(Bm.T@Bm+lam*np.eye(Bm.shape[1]),Bm.T@((tgt-YL)*wv))
            Z[S]=cc[:len(S)]+1j*cc[len(S):]; l['amp']=np.abs(Z).tolist(); l['phase']=np.angle(Z).tolist()
        after=np.real(Z@H); r10=lambda y: 10*np.log10(np.mean(y[:int(0.01*SR)]**2)/np.mean(tgt[:int(0.01*SR)]**2))
        rep.append('v%d %+.1f->%+.1f dB (%d short)'%(v,r10(before),r10(after),len(S)))
    json.dump(m,open(path,'w')); print(mdir,d,'bank vs recording 0-10 ms:',' '.join(rep),flush=True)
