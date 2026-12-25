"""Tom redo (2026-12-20): each strong partial's level and decay matched at its own spectral peak (1/3-octave bands
cannot separate the main mode's two poles, 6 Hz apart). Per layer, for the strongest isolated slots below 1.5 kHz:
the peak level at the slot's frequency (glide included) in 0.12-0.4 s, 0.4-1 s and 1-2 s, engine against the
recording; the decay moved by the slope of the difference and the level by the difference in the first window.
Three passes through the engine; the best kept. Then the noise layer and click recomputed from the residual."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset, dewarp2
from pipeline import band_env_model
WINS=[(0.12,0.4),(0.4,1.0),(1.0,1.8),(1.8,2.8)]   # to 2.8 s: the tail beating (10"/12") is set by the pair's levels after 2 s
def spec(s,a,b):
    a=int(a*SR); b=min(int(b*SR),len(s)); seg=s[a:b]*np.hanning(b-a); N=1<<19
    return np.fft.rfftfreq(N,1/SR), 20*np.log10(np.abs(np.fft.rfft(seg,N))+1e-12)
def gam(l,a,b):
    t=np.linspace(a,b,64); return float(np.mean(l['glide_g']*np.exp(-t/l['glide_tau'])+l.get('glide_g2',0.0)*np.exp(-t/l.get('glide_tau2',1.0))))
def render(path,v,nl,n,**kw):
    e=ModalDrum(path,vel_range_db=0,variation=False,**kw); e.strike(1-(v-1)/(nl-1)); y=e.render(n+int(0.05*SR)); y=y[onset(y):][:n]
    return np.r_[y,np.zeros(n-len(y))]
def run(drum,passes=3,gain=0.7):
    path=f'models/{drum}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L); tmp=f'/tmp/pd_{drum}.json'; rep=[]
    for i,l in enumerate(L):
        v=i+1; x,_=sf.read(f'wav/{drum}_v{v}.wav'); t0=json.load(open(f'ana/{drum}_v{v}.json'))['t0']; xs=x[onset(x):]
        F=np.array(l['freq']); D=np.array(l['decay']); A=np.array(l['amp']); W=np.array(l.get('glide_w',np.ones(len(F))))
        wins=[(a,b) for a,b in WINS if b<=len(xs)/SR]
        # only the main pair and the slots in the fundamental's glide sweep are measured glide-removed; partly gliding
        # partials (w 0.5-0.75) smear there instead (16" 226 Hz and 14" 718 Hz went 10-20 dB off that way)
        fm=F[np.argmax(np.where(F<600,A**2/np.maximum(D,0.3),0))]; top=fm*(1+l['glide_g']+l.get('glide_g2',0.0))*1.05
        swept=(F>fm*0.9)&(F<max(top,fm*1.10))
        # gliding partials (w >= 0.5) are measured on glide-removed copies of both signals (their peak smears over a
        # window during a big glide: 15" v1 read 86.0 Hz against 88.7 predicted, and its fundamental's decay was driven
        # to the floor); the others on the signals as they are, at f (1 + w gam)
        G=[(l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))]
        dw=lambda s: dewarp2(s,0,G)[:len(s)]
        SX=[spec(xs,a,b) for a,b in wins]; xd=dw(xs); SXd=[spec(xd,a,b) for a,b in wins]; top=SX[0][1].max()
        # candidates: strong at 0.4 s, below 1.5 kHz, no comparable slot within max(3 Hz, 1.2 %)
        El=np.where(A>0,A**2/(2*np.maximum(D,0.05))*np.exp(-2*D*0.4),0); cand=[]
        for k in np.argsort(-El)[:80]:
            if F[k]>3000 or El[k]<=0: continue
            nb=np.where((np.abs(F-F[k])<max(3.0,0.012*F[k]))&(El>0.3*El[k]))[0]
            if len(nb)==1: cand.append(k)
            if len(cand)==40: break
        def lev(S,Sd,k,w):
            if swept[k]: (f,P),fc=Sd,F[k]
            else: (f,P),fc=S,F[k]*(1+W[k]*gam(l,*wins[w]))
            mk=(f>fc*0.995-0.5)&(f<fc*1.005+0.5); return P[mk].max()
        best=None; hist=[]
        for p in range(passes+1):
            l.update(decay=D.tolist(),amp=A.tolist()); json.dump(m,open(tmp,'w'))
            y=render(tmp,v,nl,len(xs)); SY=[spec(y,a,b) for a,b in wins]; yd=dw(y); SYd=[spec(yd,a,b) for a,b in wins]
            errs=[]; upd=[]
            for k in cand:
                lx=np.array([lev(SX[w],SXd[w],k,w) for w in range(len(wins))]); ly=np.array([lev(SY[w],SYd[w],k,w) for w in range(len(wins))])
                use=lx>top-70
                if not use[0]: continue
                d=ly-lx; errs+=list(np.abs(d[use])); upd.append((k,d,use))
            score=float(np.median(errs)) if errs else 0.0; hist.append(score)
            if best is None or score<best[0]: best=(score,D.copy(),A.copy())
            if p==passes: break
            tc=np.array([(a+b)/2 for a,b in wins])
            for k,d,use in upd:
                if use.sum()>=2:
                    sl=np.polyfit(tc[use],d[use],1)[0]                     # dB/s, + = model too loud later on
                    D[k]=max(D[k]+gain*np.clip(sl,-40,40)/8.686,0.5)
                    d0=d[0]-sl*0                                          # level matched in the first window
                else: d0=d[0]
                A[k]*=10**(-gain*np.clip(d0,-9,9)/20)
        _,D,A=best
        # the noise layer and click from the new residual (as refine.py)
        l.update(decay=D.tolist(),amp=A.tolist()); json.dump(m,open(tmp,'w'))
        ym=render(tmp,v,nl,len(x)-t0,noise_mix=0,use_click=False); r=x-np.r_[np.zeros(t0),ym]
        nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
        for b in nb: b['decay']=max(b['decay'],6.91/0.35)
        Lc=int(0.020*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        l.update(noise=nb,click=click.tolist()); rep.append('v%d %.1f->%.1f (%d)'%(v,hist[0],min(hist),len(cand)))
    m['fix']=m.get('fix','')+' + partial decays matched at their peaks (tools/peakdecay.py)'
    json.dump(m,open(path,'w')); print(drum,' '.join(rep),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: run(d)
