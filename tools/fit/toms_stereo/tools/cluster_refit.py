"""Tom redo (2026-12-20): the fundamental's cluster (slots within +-10 % of the main mode) re-fitted per layer by a
band fit (band_refit.py's band_fit: baseband NLS with 1-3 poles over the whole note, on the glide-removed signal), so
the pitch the ring settles on is the recording's (the cluster's slots had been taken from the shared slot table)."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/kit79/tools/fit/sp')
from modal import dewarp, onset, esprit, SR
import importlib.util
src=open('/home/claude/work/kit79/tools/fit/sp/band_refit.py').read()
ns={}; exec(src[:src.index('import pickle')].replace("sys.path.insert(0,'/home/claude/work')","sys.path.insert(0,'/home/claude/work/tomredo/fit')"),ns)
band_fit, pick = ns['band_fit'], ns['pick']
def refit(drum):
    path=f'models/{drum}.json'; m=json.load(open(path)); L=m['layers']; rep=[]
    for i,l in enumerate(L):
        v=i+1; x,_=sf.read(f'wav/{drum}_v{v}.wav'); t0=json.load(open(f'ana/{drum}_v{v}.json'))['t0']
        F=np.array(l['freq']); D=np.array(l['decay']); A=np.array(l['amp']); P=np.array(l['phase'])
        E=A**2/np.maximum(D,0.3); low=(F<600)&(A>0); fm=F[low][np.argmax(E[low])]
        g,tau=l['glide_g'],l['glide_tau']
        xu=np.r_[np.zeros(t0),dewarp(x,t0,g,tau)] if g>0 else x
        xs=xu[t0:]; b=min(len(xs)/SR-0.12,3.0)
        res=band_fit(xs,fm,0.09,0.004,b); sel=pick(res); M=sel['M']
        cl=np.where(np.abs(np.log(F/fm))<np.log(1.10))[0]
        order=cl[np.argsort(-E[cl])]
        A[cl]=0.0
        for q,k in enumerate(order[:len(M)]):
            F[k],D[k],A[k],P[k]=M[q]
        l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist())
        rep.append('v%d %s'%(v,'+'.join('%.1fHz/%.2f'%(r[0],r[1]) for r in M)))
    json.dump(m,open(path,'w')); print(drum,' | '.join(rep),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: refit(d)
