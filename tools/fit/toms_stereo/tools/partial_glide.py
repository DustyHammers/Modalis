"""Per partial glide: each strong partial's instantaneous frequency (narrow band around it) fitted as
f_k (1 + w g e^-t/tau) with the layer's fundamental glide (g, tau) fixed: w = that partial's glide relative to the
fundamental's."""
import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from modal import SR
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.ndimage import uniform_filter1d
from scipy.optimize import least_squares
def measure(d,v,nmax=8):
    m=json.load(open(f'models/{d}.json')); l=m['layers'][v-1]; x,_=sf.read(f'wav/{d}_v{v}.wav'); t0=json.load(open(f'ana/{d}_v{v}.json'))['t0']
    g,tau=l['glide_g'],l['glide_tau']; F=np.array(l['freq']); A=np.array(l['amp']); D=np.array(l['decay'])
    f0=F[np.argmax(np.where(F<600,A**2/np.maximum(D,.3),0))]
    E=np.where((F>f0*1.2)&(F<f0*5),A**2/np.maximum(D,0.3),0); cand=[k for k in np.argsort(-E) if E[k]>0][:nmax]
    out=[]
    for k in sorted(cand,key=lambda k:F[k]):
        fk=F[k]; bw=max(4.0,0.04*fk)
        sos=butter(2,[fk-bw,fk+bw],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,x[t0:]))
        inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi),int(4*SR/fk)); env=np.abs(a[1:])
        t=np.arange(len(inst))/SR; sel=(t>0.02)&(t<min(1.5,5/max(D[k],0.5)))&(env>env.max()*0.05)
        if sel.sum()<200: continue
        tt,ff=t[sel][::10],inst[sel][::10]
        r=least_squares(lambda p: p[0]*(1+p[1]*g*np.exp(-tt/tau))-ff,[fk,0.5],bounds=([fk*0.9,-1],[fk*1.1,3]),loss='soft_l1',f_scale=0.5)
        # the glide's sweep upward from f_k must stay inside the band filter, else w is unreliable
        ok=r.x[1]*g*fk<bw*0.8
        out.append((fk/f0,r.x[1],float(np.median(np.abs(r.fun))),ok))
    return f0,g,tau,out
if __name__=='__main__':
    for d in sys.argv[1:]:
        for v in (1,3):
            f0,g,tau,out=measure(d,v)
            print(d,'v%d f0 %.1f g %.2f tau %.3f |'%(v,f0,g,tau),' '.join('%.2fx:w%.2f(%.1f)%s'%(a,b,c,'' if ok else '?') for a,b,c,ok in out),flush=True)
