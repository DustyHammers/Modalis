import sys,json,numpy as np,soundfile as sf
from scipy.signal import find_peaks
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
d,v=sys.argv[1],int(sys.argv[2]); lo,hi=float(sys.argv[3]),float(sys.argv[4])
m=json.load(open(f'models/{d}.json')); nl=len(m['layers'])
x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
e=ModalDrum(f'models/{d}.json',vel_range_db=0,variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
def pk(s,a,b):
    s=s[int(a*SR):int(b*SR)]*np.hanning(int(b*SR)-int(a*SR)); N=1<<19; S=20*np.log10(np.abs(np.fft.rfft(s,N))+1e-9); f=np.fft.rfftfreq(N,1/SR)
    mk=(f>lo)&(f<hi); S=S[mk]; f=f[mk]; p,_=find_peaks(S,distance=int(1.5/(f[1]-f[0]))); p=p[np.argsort(-S[p])][:5]
    return ' '.join('%.1f@%.0f'%(f[q],S[q]) for q in sorted(p))
for a,b in ((0.02,0.15),(0.15,0.4),(0.4,1.0),(1.0,2.0)):
    print('%.2f-%.2f rec %-45s mdl %s'%(a,b,pk(x,a,b),pk(y,a,b)))
