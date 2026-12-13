import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.ndimage import uniform_filter1d
from modal import onset, SR
d='TOM_735_SPgongtom1_DRY7S'
def inst(y,fc,bw):
    sos=butter(2,[fc-bw,fc+bw],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,y))
    f=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/2/np.pi,int(0.03*SR)); e=20*np.log10(np.abs(a[1:])/np.abs(a).max()+1e-12); return f,e
# late (settled) frequencies taken from the fixed model's dominant slots; track from 0.05 to 1.2 s
for v in (1,2,4,6):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
    out=[]
    for fc_late,bw in ((41.5,4),(88,6),(130,6),(183,6),(197,6),(230,8),(280,8),(348,10)):
        # search: assume a partial at fc_late late in the note; measure frequency at 1.0 s and at 0.08 s within a widening window
        f,e=inst(x,fc_late*1.12 if fc_late<100 else fc_late,bw*2.5)
        i_late=min(int(1.0*SR),len(f)-int(0.2*SR)); i_e=int(0.08*SR)
        out.append('%5.0fHz: %.3f'%(fc_late,f[i_e]/np.median(f[i_late-2000:i_late])))
    print(f'v{v} early/late freq ratio  ',' | '.join(out))
