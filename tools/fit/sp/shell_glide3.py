"""Head vs fixed partials, model-based: the hardest original hit is fitted (0.005-0.15 s, where gliding and steady
partials differ) with every strong slot offered twice, once following the layer's measured pitch drop and once steady.
The share of each slot's energy taken by the gliding version is its glide weight (1 = head mode, 0 = shell/air)."""
import sys,json,numpy as np,soundfile as sf; sys.path.insert(0,'/home/claude/work')
from modal import onset
SR=44100
def Wt(t,l): return sum(g*ta*(1-np.exp(-t/ta)) for g,ta in ((l['glide_g'],l.get('glide_tau',0.05)),(l.get('glide_g2',0.0),l.get('glide_tau2',1.0))) if g>0)
def analyse(name,layer=1,t0=0.005,t1=0.15,ntop=48,fmax=3000):
    m=json.load(open(f'models/{name}.json')); arts=m.get('articulations')
    L=(arts['head']['layers'] if arts else m['layers'])[layer-1]; src=arts['head']['source'] if arts else name
    x,_=sf.read(f'wav/{src}_v{layer}.wav'); x=x[onset(x):]
    F=np.array(L['freq']);A=np.array(L['amp']);D=np.array(L['decay'])
    sc=A*np.exp(-D*0.03); idx=[k for k in np.argsort(-sc) if A[k]>0 and F[k]<fmax][:ntop]
    n0,n1=int(t0*SR),int(t1*SR); t=np.arange(n0,n1)/SR; W=Wt(t,L); y=x[n0:n1]
    cols=[]
    for k in idx:
        e=np.exp(-D[k]*t)
        for ph in (2*np.pi*F[k]*(t+W),2*np.pi*F[k]*t): cols+= [e*np.cos(ph),e*np.sin(ph)]
    B=np.array(cols).T; lam=1e-3*np.mean(np.sum(B*B,0)); c=np.linalg.solve(B.T@B+lam*np.eye(B.shape[1]),B.T@y)
    c=c.reshape(len(idx),2,2); eg=np.sum(c[:,0,:]**2,1); ef=np.sum(c[:,1,:]**2,1)
    return L['glide_g'],[(F[k],eg[j]/(eg[j]+ef[j]+1e-30),np.sqrt(eg[j]+ef[j]),k) for j,k in enumerate(idx)]
if __name__=='__main__':
    for name in sys.argv[1:]:
        g,r=analyse(name); r=sorted(r)
        print('%s (layer glide g %.2f)  glide weight per slot, strongest marked *'%(name,g))
        amax=max(a for f,w,a,k in r)
        print('   '+'  '.join('%.0f:%.2f%s'%(f,w,'*' if a>0.3*amax else '') for f,w,a,k in r))
