"""Per layer, engine (exact layer, no hit variation) against the recording: the worst error (dB) over the 8 strongest
1/3-octave bands in 20-100 ms, 0.1-0.3 s and 0.3-1 s, and the main mode's pitch (cents) in 0.15-0.4 s and 1-2 s."""
import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
import evalb as E
def peak(x,f0,a,b):   # the energy-weighted centre of the main mode's region (split pairs make a peak pick flip)
    s=x[int(a*SR):int(b*SR)]*np.hanning(int(b*SR)-int(a*SR)); N=1<<19; S=np.abs(np.fft.rfft(s,N))**2; f=np.fft.rfftfreq(N,1/SR)
    m=(f>f0*0.93)&(f<f0*1.10); return np.sum(f[m]*S[m])/np.sum(S[m])
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=len(m['layers']); out=[]
    for v in range(1,nl+1):
        l=m['layers'][v-1]; f0=l.get('glide_g') is not None and None
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(f'models/{d}.json',vel_range_db=0,variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
        Lx=E.levels(x); Ly=E.levels(y); strong=np.argsort(-Lx[:,1])[:8]
        worst=[np.max(np.abs(Ly[strong,w]-Lx[strong,w])) for w in (1,2,3)]
        wb=[int(np.sqrt(np.prod(E.BANDS[strong[np.argmax(np.abs(Ly[strong,w]-Lx[strong,w]))]]))) for w in (1,2,3)]
        F=np.array(l['freq']);A=np.array(l['amp']);D=np.array(l['decay']);En=A**2/np.maximum(D,.3); fm=F[(F<600)][np.argmax(En[F<600])]
        c=[1200*np.log2(peak(y,fm,a,b)/peak(x,fm,a,b)) for a,b in ((0.15,0.4),(1.0,2.0))]
        out.append('v%d %s|%+.0f/%+.0f'%(v,'/'.join('%.0f@%d'%(q,b) for q,b in zip(worst,wb)),c[0],c[1]))
    print(d,' '.join(out),flush=True)
