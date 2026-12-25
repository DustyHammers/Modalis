"""Tom redo (2026-12-20): band matching through the engine, per layer. Per 1/3-octave band, the modes there are
scaled so the engine's band level matches the recording's in 20-100 ms, and their decay rates moved so the
level's fall from there to the ring (100-300 ms, 0.3-1 s, 1-2.5 s) matches. Then the layer's noise bands and
recorded click are recomputed from the new residual (the click is replaced later by transient_fit.py)."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset, dewarp2
from pipeline import band_env_model, synth_warped
import evalb as E
TC=np.array([0.01,0.06,0.2,0.65,1.75])
def render(path,v,nl,n):
    e=ModalDrum(path,vel_range_db=0,variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(n+int(0.05*SR)); return y[onset(y):][:n]
def refine(drum,iters=int(os.environ.get('IT','8')),gain=0.7):
    path=f'models/{drum}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L); tmp=f'/tmp/rf_{drum}.json'
    rep=[]
    for i,l in enumerate(L):
        v=i+1; x,_=sf.read(f'wav/{drum}_v{v}.wav'); j=json.load(open(f'ana/{drum}_v{v}.json')); t0=j['t0']
        # band levels on glide-removed copies of both signals: during a big glide the fundamental's early energy sits a
        # band above its slot (15" v1: ~95 Hz at 20-100 ms over a 78 Hz slot) and was credited to the wrong slots
        G=[(l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))]
        dw=(lambda s_: dewarp2(s_,0,G)[:len(s_)]) if os.environ.get('DEWARP') else (lambda s_: s_)
        xs=x[onset(x):]; Lx=E.levels(dw(xs)); ref=Lx.max(); ok=Lx>ref-50
        F=np.array(l['freq']); D=np.array(l['decay']); A=np.array(l['amp']); P=np.array(l['phase'])
        band=np.array([next((b for b,(lo,hi) in enumerate(E.BANDS) if lo<=f<hi),-1) for f in F])
        # the main mode's cluster (band-fitted in glide2.py, decays exact per pole): its level scaled, decays kept
        fm=F[np.argmax(np.where(F<600,A**2/np.maximum(D,0.3),0))]
        # the main pair and every slot inside the fundamental's glide sweep are left to peakdecay.py (matched at their
        # own peaks): on the raw signal their early energy sits bands above them (15" v1: ~95 Hz over a 78 Hz slot)
        top=fm*(1+l['glide_g']+l.get('glide_g2',0.0))*1.05; clu=(F>fm*0.9)&(F<max(top,fm*1.10))
        hist=[]
        best=None
        for it in range(iters+1):
            l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist()); json.dump(m,open(tmp,'w'))
            y=render(tmp,v,nl,len(xs)); y=np.r_[y,np.zeros(len(xs)-len(y))]
            # where the recording is below the 50 dB range but the model is not, the model is pulled down to that floor
            Ly=E.levels(dw(y)); err=np.where(ok,Ly-Lx,np.where(Ly>ref-50,Ly-(ref-50),np.nan))
            score=np.nanmedian(np.abs(err[:,1:])); hist.append(score)
            if best is None or score<best[0]: best=(score,F.copy(),D.copy(),A.copy(),P.copy())
            if it==iters: break
            for b in range(len(E.BANDS)):
                ks=np.where((band==b)&(A>0)&~clu)[0]
                if not len(ks): continue
                e=err[b]
                w1=1 if np.isfinite(e[1]) else (2 if np.isfinite(e[2]) else None)
                if w1 is None: continue
                A[ks]*=10**(-gain*np.clip(e[w1],-9,9)/20)
                late=[w for w in (2,3,4) if w>w1 and np.isfinite(e[w])]
                kd=ks[~clu[ks]]
                for wl in late:   # each late window matched on the modes that dominate it (two-slope bands)
                    if not len(kd): break
                    slope=(e[wl]-e[w1])/(TC[wl]-TC[w1])          # dB/s, + = model too loud late
                    # the decay moved on the modes that make the band's level in that window (each mode's energy
                    # there, analytically), so a slot ringing on where it should not is the one damped
                    wa,wb=E.WIN[wl]; dk=np.maximum(D[kd],0.05)
                    El=A[kd]**2/(4*dk)*(np.exp(-2*dk*wa)-np.exp(-2*dk*wb)); main=kd[El>=0.25*El.max()]
                    D[main]=np.maximum(D[main]+gain*np.clip(slope,-40,40)/8.686/len(late),0.5)
        _,F,D,A,P=best
        # the noise layer and the recorded click from the new residual (as solve_layer)
        # the residual against the engine's own modes (no noise layer, no click), aligned at the onset
        l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist()); json.dump(m,open(tmp,'w'))
        e=ModalDrum(tmp,vel_range_db=0,variation=False,noise_mix=0,use_click=False); e.strike(1-(v-1)/(nl-1))
        ym=e.render(len(x)-t0+int(0.05*SR)); ym=ym[onset(ym):][:len(x)-t0]
        y=np.r_[np.zeros(t0),ym,np.zeros(len(x)-t0-len(ym))]; r=x-y
        nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
        for b in nb: b['decay']=max(b['decay'],6.91/0.35)
        Lc=int(0.020*SR); fade=int(0.005*SR); click=r[t0:t0+Lc].copy(); click[-fade:]*=np.linspace(1,0,fade)
        l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist(),noise=nb,click=click.tolist())
        rep.append('v%d %.1f->%.1f'%(v,hist[0],min(hist)))
        json.dump(m,open(path,'w'))
    m['fix']=m.get('fix','')+' + band-matched through the engine (tools/refine.py)'
    json.dump(m,open(path,'w')); print(drum,' '.join(rep),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: refine(d)
