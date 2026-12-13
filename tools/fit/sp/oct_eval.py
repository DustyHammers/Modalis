import sys, json, numpy as np, soundfile as sf, os, shutil, tempfile
sys.path.insert(0,'/home/claude/work')
from modal import *; from engine import ModalDrum
from scipy.signal import butter, sosfiltfilt, hilbert
from oct_refit_lib import peaks
def env(y,f,bw=0.03): return np.abs(hilbert(sosfiltfilt(butter(3,[f*(1-bw),f*(1+bw)],'band',fs=SR,output='sos'),y)))
def ev(path,d,v):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); xs=x[onset(x):]
    tmp=f'/tmp/{d}.json'; shutil.copy(path,tmp)
    m=ModalDrum(tmp,vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(xs)); y=y[onset(y):]; y=np.r_[y,np.zeros(len(xs)-len(y))]
    b=len(xs)/SR-0.12; pk=peaks(xs,0.05,b-0.03,6); errs=[]
    for f in pk:
        ex,ey=env(xs,f),env(y,f)
        for a,c in ((0.02,0.12),(0.12,0.3),(0.3,b)):
            i,j=int(a*SR),int(c*SR); errs.append(10*np.log10(np.mean(ey[i:j]**2)+1e-20)-10*np.log10(np.mean(ex[i:j]**2)+1e-20))
    e=np.array(errs).reshape(len(pk),3)
    hp=lambda s: sosfiltfilt(butter(3,1500,'high',fs=SR,output='sos'),s)
    hf=[20*np.log10(np.sqrt(np.mean(hp(y)[int(a*SR):int(c*SR)]**2))/np.sqrt(np.mean(hp(xs)[int(a*SR):int(c*SR)]**2))) for a,c in ((0,.03),(.03,.15))]
    return pk,e,hf
for d in sys.argv[1:]:
    print('=====',d)
    for v in range(1,8):
        pk,e0,h0=ev(f'models_oct_v2_backup/{d}.json',d,v); _,e1,h1=ev(f'models/{d}.json',d,v)
        print(' v%d  rms err old %4.1f new %4.1f | max old %4.1f new %4.1f | HF>1.5k 0-30ms %+.1f/%+.1f 30-150 %+.1f/%+.1f'%(v,np.sqrt(np.mean(e0**2)),np.sqrt(np.mean(e1**2)),np.abs(e0).max(),np.abs(e1).max(),h0[0],h1[0],h0[1],h1[1]))
        print('      new per peak (early/mid/late):',' '.join('%d:%+.0f/%+.0f/%+.0f'%(f,*r) for f,r in zip(pk,e1)))
