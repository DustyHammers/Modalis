import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
from engine import ModalDrum, SR
from modal import onset
D=['TOM_736_SPoctoban1_DRY7S','TOM_737_SPoctoban2_DRY7S','TOM_738_SPoctoban3_DRY7S','TOM_739_SPoctoban4_DRY7S']
bands=[(60,250),(250,500),(500,1000),(1000,2000),(2000,4000),(4000,12000)]
wins=[(0,.03),(.03,.1),(.1,.3),(.3,.6),(.6,1.0)]
def lv(y,b,w):
    s=sosfiltfilt(butter(4,b,'band',fs=SR,output='sos'),y); a,c=int(w[0]*SR),int(w[1]*SR); seg=s[a:c]
    return 10*np.log10(np.mean(seg**2)+1e-20) if len(seg) else np.nan
def peaks(y,t0,t1):
    seg=y[int(t0*SR):int(t1*SR)]
    if len(seg)<2048: return []
    S=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),1<<16)); f=np.fft.rfftfreq(1<<16,1/SR)
    S[f<50]=0; idx=[]
    for _ in range(3):
        i=int(np.argmax(S)); idx.append((round(f[i]),round(20*np.log10(S[i]+1e-12)))); S[max(0,i-60):i+60]=0
    return idx
for d in D:
    print('=====',d)
    for v in (1,3,5,7):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        m=ModalDrum(f'models/{d}.json',vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(x))
        ref=lv(x,(60,12000),(0,.1)); ref2=lv(y,(60,12000),(0,.1))
        print(f' v{v} len {len(x)/SR:.2f}s  f_main {m.f_main:.0f}')
        for b in bands:
            print(f'   {b[0]:5d}-{b[1]:5d}', '  '.join('%6.1f/%6.1f'%(lv(x,b,w)-ref,lv(y,b,w)-ref2) for w in wins))
        print('   late peaks orig', peaks(x,.3,.8),' eng',peaks(y,.3,.8))
