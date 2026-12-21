import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import butter, sosfiltfilt, hilbert
import evalb as E
def rip(x,lo,hi):
    sos=butter(3,[lo,hi],'band',fs=SR,output='sos'); e=20*np.log10(np.abs(hilbert(sosfiltfilt(sos,x)))+1e-9)
    s=e[int(0.4*SR):int(2.0*SR)]; t=np.arange(len(s)); lvl=np.mean(s); s=s-np.polyval(np.polyfit(t,s,2),t); return np.std(s),lvl
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=len(m['layers'])
    for v in (5,6,7):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(f'models/{d}.json',variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
        top=max(rip(x,lo,hi)[1] for lo,hi in E.BANDS[:18]); res=[]
        for lo,hi in E.BANDS[:18]:
            rx,lx=rip(x,lo,hi); ry,ly=rip(y,lo,hi)
            if lx>top-35 and ry-rx>1.5: res.append('%d: rec %.1f mdl %.1f (%.0f dB)'%(np.sqrt(lo*hi),rx,ry,lx-top))
        print(d[4:],'v%d'%v,' ; '.join(res) or 'none',flush=True)
