import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf, json
from scipy.signal import stft
from engine import ModalDrum, SR
from modal import onset
d='TOM_735_SPgongtom1_DRY7S'
def ridge(y,lo,hi,ts):
    f,t,Z=stft(y,SR,nperseg=8192,noverlap=8192-441,nfft=1<<16); A=np.abs(Z); m=(f>=lo)&(f<=hi)
    out=[]
    for tt in ts:
        k=np.argmin(np.abs(t-(tt+8192/2/SR)))
        col=A[m,k]; i=np.argmax(col)
        # parabolic interp
        if 0<i<len(col)-1:
            a,b,c=np.log(col[i-1:i+2]+1e-12); p=0.5*(a-c)/(a-2*b+c); fr=f[m][i]+p*(f[1]-f[0])
        else: fr=f[m][i]
        out.append(fr)
    return out
ts=[0.1,0.2,0.3,0.5,0.8,1.2,1.8,2.5]
print('time s           '+' '.join('%6.1f'%t for t in ts))
m0=json.load(open(f'models/{d}.json'))
for v in range(1,8):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
    e=ModalDrum(f'models/{d}.json',vel_range_db=0); e.strike(1-(v-1)/6); y=e.render(len(x))
    L=m0['layers'][v-1]
    for nm,s in (('orig',x),('fix ',y)):
        valid=[t for t in ts if t< len(x)/SR-0.3]
        r1=ridge(s,35,70,valid); r2=ridge(s,75,125,valid)
        print(f'v{v} {nm} f1 '+' '.join('%6.1f'%a for a in r1)); print(f'      {nm} f2 '+' '.join('%6.1f'%a for a in r2))
    print(f'      model glide g={L["glide_g"]:.2f} tau={L["glide_tau"]:.3f}')
