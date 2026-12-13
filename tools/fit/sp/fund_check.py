import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, hilbert
from engine import ModalDrum, SR
from modal import onset
def t60(y,f0):
    sos=butter(3,[f0*0.85,f0*1.18],'band',fs=SR,output='sos'); e=np.abs(hilbert(sosfiltfilt(sos,y)))
    db=20*np.log10(e/e.max()+1e-12); i0=int(np.argmax(e)); i0=max(i0,int(0.15*SR))
    i1=i0+np.argmax(db[i0:]<db[i0]-30) if np.any(db[i0:]<db[i0]-30) else len(db)-int(0.05*SR)
    if i1-i0<2000: return np.nan
    sl=np.polyfit(np.arange(i0,i1)/SR,db[i0:i1],1)[0]; return -60/sl
res={}
for d in [l.strip() for l in open('drums.txt')]:
    row=[]
    for v in range(1,8):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        m=ModalDrum(f'models/{d}.json',vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(x)+int(1.5*SR))
        a=t60(x[:len(x)-int(0.12*SR)],m.f_main); b=t60(y,m.f_main); row.append((a,b))
    res[d]=row
    print(f'{d:26s}','  '.join('%4.1f/%4.1f'%(a,b) for a,b in row))
np.save('fund_check.npy',res,allow_pickle=True)
