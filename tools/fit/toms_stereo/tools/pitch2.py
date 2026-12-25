import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
WINS=((0.03,0.15),(0.15,0.4),(0.4,1.0),(1.0,2.0))
def peak(x,f0,a,b):
    s=x[int(a*SR):int(b*SR)]*np.hanning(int(b*SR)-int(a*SR)); N=1<<20; S=np.abs(np.fft.rfft(s,N)); f=np.fft.rfftfreq(N,1/SR)
    m=(f>f0*0.8)&(f<f0*1.35); return f[m][np.argmax(S[m])]
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=len(m['layers']); f0=m['f0']; out=[]
    for v in range(1,nl+1):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(f'models/{d}.json',vel_range_db=0); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)); y=y[onset(y):]
        c=[1200*np.log2(peak(y,f0,a,b)/peak(x,f0,a,b)) for a,b in WINS]
        out.append('v%d %s'%(v,'/'.join('%+.0f'%q for q in c)))
    print(d,'f0 %.1f'%f0,'cents model-rec (30-150ms/150-400/400-1000/1-2s):',' '.join(out),flush=True)
