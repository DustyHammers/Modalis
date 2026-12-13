import sys,json,numpy as np; sys.path.insert(0,'/home/claude/work')
from tr_eval import lv,OB,SR
from transient_fit import ricker
from scipy.signal import butter,sosfilt
from engine import BURST_BANDS
SOS=[butter(2,[lo,min(hi,20000)],'band',fs=SR,output='sos') for lo,hi in BURST_BANDS]
_rb=np.random.default_rng(0).standard_normal(1<<16); BN=[1/np.sqrt(np.mean(sosfilt(s_,_rb)[2000:]**2)) for s_ in SOS]
def synth(tr,n,seed):
    t=np.arange(n)/SR
    ym=sum((a*np.exp(-d*t)*np.cos(2*np.pi*f*t+p) for f,d,a,p in tr['modes']),np.zeros(n))
    yp=sum((a*ricker(n,tc,fp) for tc,fp,a in tr['pulses']),np.zeros(n))
    rng=np.random.default_rng(seed); yb=np.zeros(n)
    for (pk,tp,d),s_,b_ in zip(tr['burst'],SOS,BN):
        if pk<=0: continue
        env=np.where(t<tp,t/max(tp,1e-4),np.exp(-d*np.maximum(t-tp,0)))*pk; yb+=sosfilt(s_,rng.standard_normal(n))*b_*env
    return ym,yp,yb
def diag(old_p,new_p,art='head'):
    o=json.load(open(old_p)); m=json.load(open(new_p))
    Lo=o['articulations'][art]['layers'] if 'articulations' in o else o['layers']; Ln=m['articulations'][art]['layers'] if 'articulations' in m else m['layers']
    for i,(lo_,ln_) in enumerate(zip(Lo,Ln)):
        n=SR//10; c=np.r_[np.array(lo_['click']),np.zeros(n)][:n]
        acc=[]
        for seed in range(3):
            ym,yp,yb=synth(ln_['transient'],n,seed); acc.append([lv(ym+yp+yb,b,0,.02) for b in OB])
        tot=np.mean(acc,0); ym,yp,yb=synth(ln_['transient'],n,0)
        print(f' {art} v{i+1} click',' '.join('%6.1f'%lv(c,b,0,.02) for b in OB),'| model-click',' '.join('%+5.1f'%(t_-lv(c,b,0,.02)) for t_,b in zip(tot,OB)),
              '| burst',' '.join('%6.1f'%lv(yb,b,0,.02) for b in OB[2:]),'| det err',' '.join('%6.1f'%lv(c-ym-yp,b,0,.02) for b in OB))
if __name__=='__main__': diag(sys.argv[1],sys.argv[2],sys.argv[3] if len(sys.argv)>3 else 'head')
