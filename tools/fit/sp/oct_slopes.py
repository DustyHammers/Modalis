import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf, json
from scipy.signal import butter, sosfiltfilt, hilbert
from engine import ModalDrum, SR
from modal import onset
D=['TOM_736_SPoctoban1_DRY7S','TOM_737_SPoctoban2_DRY7S','TOM_738_SPoctoban3_DRY7S','TOM_739_SPoctoban4_DRY7S']
def env(y,f,bw=0.04):
    s=sosfiltfilt(butter(3,[f*(1-bw),f*(1+bw)],'band',fs=SR,output='sos'),y); return np.abs(hilbert(s))
def slope(e,a,b):
    i,j=int(a*SR),int(b*SR); db=20*np.log10(e[i:j]+1e-12); p=np.polyfit(np.arange(i,j)/SR,db,1); return p[0],np.polyval(p,a)
def peaks(y,t0,t1,n=4):
    seg=y[int(t0*SR):int(t1*SR)]; S=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),1<<16)); f=np.fft.rfftfreq(1<<16,1/SR)
    S[(f<70)|(f>1500)]=0; out=[]
    for _ in range(n):
        i=int(np.argmax(S)); out.append(f[i]); S[max(0,i-80):i+80]=0
    return out
for d in D:
    print('=====',d)
    for v in range(1,8):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]; L=len(x)/SR; b=L-0.15
        m=ModalDrum(f'models/{d}.json',vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(x))
        pk=sorted(peaks(x,.12,b))
        ref=20*np.log10(np.max(np.abs(x))); refy=20*np.log10(np.max(np.abs(y)))
        s=[]
        for f in pk:
            ex,ey=env(x,f),env(y,f); so,lo=slope(ex,.08,b); se,le=slope(ey,.08,b)
            s.append('%4.0fHz T60 %4.2f/%4.2f lvl %5.1f/%5.1f'%(f,-60/so if so<0 else 99,-60/se if se<0 else 99,lo-ref,le-refy))
        print(f' v{v}',' | '.join(s))
