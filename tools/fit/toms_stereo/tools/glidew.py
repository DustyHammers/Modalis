"""Tom redo (2026-12-20): a glide weight per slot (the engine's glide_w: f(t) = f_k (1 + w_k gam(t))).
Measured on the recordings, the toms' partials either glide with the fundamental (w ~ 1) or stay put (w ~ 0; on
several drums at fixed frequencies, e.g. ~101 Hz in the 18", ~115 Hz in the 16"), while the engine glided every
mode fully. Each slot's w (one value for all layers) is chosen by coordinate descent to minimise the time-domain
error over the first 0.6 s, jointly over the layers, with amplitudes solved (ridge) in exactly the engine's phase
model  phi = 2 pi f (t + w W(t)),  W(t) = sum g tau (1 - e^-t/tau). The fundamental's cluster keeps w = 1.
Then every layer's amplitudes are re-solved over 3 s with the chosen weights."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from modal import SR
ALPHA=1e-3
def Wt(t,l): return sum(g*ta*(1-np.exp(-t/ta)) for g,ta in ((l['glide_g'],l['glide_tau']),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))) if g>0)
def cols(f,d,w,t,W):
    ph=2*np.pi*f*(t+w*W); e=np.exp(-d*t); return e*np.cos(ph), e*np.sin(ph)
class Layer:
    def __init__(s,x,t0,l,on,w,dur):
        s.l=l; i0=t0+int(0.003*SR); n=min(len(x)-i0-int(0.12*SR),int(dur*SR))
        s.t=(i0-t0+np.arange(n))/SR; s.W=Wt(s.t,l)
        # the attack weighted 3x (0-0.1 s): a slot may not trade a wrong early sweep for a better fit later on
        # (16" v1: slots at 105-112 Hz took w 1.2 and swept through 113-160 Hz at the strike, where the recording is quiet)
        s.wt=np.sqrt(np.where(s.t<0.1,3.0,1.0)) if dur<1.0 else np.ones(n)
        s.y=x[i0:i0+n]*s.wt; s.yy=float(s.y@s.y)
        s.F=np.array(l['freq']); s.D=np.maximum(np.array(l['decay']),0.5); s.on=np.where(on)[0]
        s.B=np.empty((n,2*len(s.on)))
        for j,k in enumerate(s.on): c0,c1=cols(s.F[k],s.D[k],w[k],s.t,s.W); s.B[:,2*j]=c0*s.wt; s.B[:,2*j+1]=c1*s.wt
        s.G=s.B.T@s.B; s.b=s.B.T@s.y; s.pos={k:j for j,k in enumerate(s.on)}
    def err(s):
        G=s.G+ALPHA*np.mean(np.diag(s.G))*np.eye(len(s.G)); c=np.linalg.solve(G,s.b)
        return float(s.yy-2*c@s.b+c@s.G@c)/s.yy, c
    def setw(s,k,w):
        j=s.pos[k]; c0,c1=cols(s.F[k],s.D[k],w,s.t,s.W); c0=c0*s.wt; c1=c1*s.wt; s.B[:,2*j]=c0; s.B[:,2*j+1]=c1
        r0=s.B.T@c0; r1=s.B.T@c1
        s.G[:,2*j]=r0; s.G[2*j,:]=r0; s.G[:,2*j+1]=r1; s.G[2*j+1,:]=r1
        s.b[2*j]=c0@s.y; s.b[2*j+1]=c1@s.y
def run(drum):
    path=f'models/{drum}.json'; m=json.load(open(path)); L=m['layers']; nl=len(L)
    on=np.any([np.array(l['amp'])>0 for l in L],axis=0); K=len(on)
    X=[]; T0=[]
    for v in range(1,nl+1):
        x,_=sf.read(f'wav/{drum}_v{v}.wav'); X.append(x); T0.append(json.load(open(f'ana/{drum}_v{v}.json'))['t0'])
    # the fundamental's cluster (w = 1): slots within 10 % of each layer's main mode
    E=np.mean([np.array(l['amp'])**2/np.maximum(np.array(l['decay']),0.3) for l in L],axis=0)
    cl=set()
    for l in L:
        F=np.array(l['freq']); A=np.array(l['amp']); D=np.array(l['decay'])
        fm=F[np.argmax(np.where(F<600,A**2/np.maximum(D,0.3),0))]
        # and every slot inside the range the fundamental sweeps while it glides: a stationary slot there absorbs the
        # sweep early and then rings on above the settled pitch (15" v1: slots at 87 / 90 Hz over a 78 Hz fundamental)
        top=fm*(1+l['glide_g']+l.get('glide_g2',0.0))*1.05
        cl|=set(np.where((F>fm*0.9)&(F<max(top,fm*1.10))&on)[0])
    w=np.ones(K)
    # the layers with real glide take part (soft hits barely glide: their error cannot tell w)
    use=[i for i in range(nl) if L[i]['glide_g']>=0.04] or [0]
    LY=[Layer(X[i],T0[i],L[i],on,w,0.6) for i in use]
    e0=np.mean([ly.err()[0] for ly in LY])
    tot=lambda: np.mean([ly.err()[0] for ly in LY])
    order=[k for k in np.argsort(-E) if on[k] and k not in cl][:64]
    cur=e0
    for grid in ((0.0,0.5,1.0),(-0.25,0.0,0.25)):
        for k in order:
            base=w[k]; cands=[q for q in grid] if grid[0]==0.0 else [float(np.clip(base+q,0,1.0)) for q in grid]   # no slot glides more than the fundamental
            best=(cur,base)
            for q in cands:
                if q==base: continue
                for ly in LY: ly.setw(k,q)
                e=tot()
                if e<best[0]-1e-5: best=(e,q)
            w[k]=best[1]; cur=best[0]
            for ly in LY: ly.setw(k,w[k])
    # every layer's amplitudes re-solved over 3 s with the chosen weights
    for i,l in enumerate(L):
        ly=Layer(X[i],T0[i],l,on,w,3.0); _,c=ly.err()
        A=np.zeros(K); P=np.zeros(K); A[ly.on]=np.hypot(c[0::2],c[1::2]); P[ly.on]=np.arctan2(-c[1::2],c[0::2])
        l.update(amp=A.tolist(),phase=P.tolist(),decay=np.maximum(np.array(l['decay']),0.5).tolist(),glide_w=w.tolist())
    json.dump(m,open(path,'w'))
    F=np.array(L[0]['freq']); ch=[k for k in order if w[k]<0.99]
    print(drum,'0.6 s error %.3f -> %.3f (%d layers); w<1 on %d of %d: %s'%(e0,cur,len(LY),len(ch),len(order),
          ' '.join('%.0f:%.2f'%(F[k],w[k]) for k in sorted(ch,key=lambda k:F[k])[:24])),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: run(d)
