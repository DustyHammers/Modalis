import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import butter,sosfiltfilt,hilbert
TS=(0.02,0.05,0.1,0.2,0.4,0.8,1.5)
def track(x,f0,bw=0.25):
    s=sosfiltfilt(butter(2,[f0*(1-bw),f0*(1+bw)],'band',fs=SR,output='sos'),x)
    f=np.diff(np.unwrap(np.angle(hilbert(s))))*SR/(2*np.pi)
    return [np.median(f[int(t*SR)-int(0.006*SR):int(t*SR)+int(0.006*SR)]) for t in TS]
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=len(m['layers']); f0=m['f0']
    for v in (1,4,7):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(f'models/{d}.json',vel_range_db=0); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)); y=y[onset(y):]
        a=track(x,f0); b=track(y,f0)
        print('%s v%d  cents (model-rec) at %s: %s'%(d,v,'/'.join(str(t) for t in TS),' '.join('%+.0f'%(1200*np.log2(q/p)) for p,q in zip(a,b))))
