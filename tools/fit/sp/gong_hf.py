import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf, json
from scipy.signal import stft
from engine import ModalDrum, SR
from modal import onset
d='TOM_735_SPgongtom1_DRY7S'
def ridge(y,lo,hi,ts,nper=4096):
    f,t,Z=stft(y,SR,nperseg=nper,noverlap=nper-220,nfft=1<<16); A=np.abs(Z); m=(f>=lo)&(f<=hi); out=[]
    for tt in ts:
        k=np.argmin(np.abs(t-(tt+nper/2/SR))); col=A[m,k]; i=np.argmax(col); out.append(f[m][i])
    return out
ts=[0.03,0.06,0.1,0.15,0.25,0.4,0.7,1.0]
# late-time partial frequencies of the original (reference rest values)
for v in (1,4):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
    e=ModalDrum(f'models/{d}.json',vel_range_db=0); e.strike(1-(v-1)/6); y=e.render(len(x))
    print(f'=== v{v}   t(s): '+' '.join('%6.2f'%t for t in ts))
    for lo,hi in ((150,215),(215,260),(300,420),(500,800),(1400,1800)):
        r0=ridge(x,lo,hi,ts); r1=ridge(y,lo,hi,ts)
        print(f' {lo}-{hi} orig ',' '.join('%6.0f'%a for a in r0),'  ratio first/last %.3f'%(r0[0]/r0[-1]))
        print(f' {lo}-{hi} eng  ',' '.join('%6.0f'%a for a in r1),'  ratio first/last %.3f'%(r1[0]/r1[-1]))
