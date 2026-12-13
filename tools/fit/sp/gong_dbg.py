import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.ndimage import uniform_filter1d
from engine import ModalDrum, SR
from modal import onset
def track(y,f0,bw=0.25):
    sos=butter(3,[f0*(1-bw),f0*(1+bw)],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,y))
    inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/2/np.pi,int(2*SR/f0)); env=20*np.log10(np.abs(a[1:])/np.abs(a).max()+1e-9)
    ts=[0.02,0.05,0.1,0.2,0.4,0.8,1.2]
    return ' '.join('%6.1f'%inst[int(t*SR)] if (int(t*SR)<len(inst) and env[int(t*SR)]>-45) else '   -  ' for t in ts)
print('times (s):          0.02   0.05   0.1    0.2    0.4    0.8    1.2')
d='TOM_735_SPgongtom1_DRY7S'
for f0 in (44,93,132):
    print(f'--- partial ~{f0} Hz')
    for v in (1,2,4,7):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        m=ModalDrum(f'models/{d}.json',vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(x))
        print(f' v{v} original  ',track(x,f0)); print(f' v{v} engine    ',track(y,f0))
