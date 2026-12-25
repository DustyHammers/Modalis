"""How far each region's spectrum glides: the frequency scale (cents) that best maps the early spectrum (15-45 ms) onto
the settled one (150-300 ms), by log-spectrum correlation on a log-frequency axis. Recording against engine."""
import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
def logspec(x,a,b,lo,hi,n=2400):
    s=x[int(a*SR):int(b*SR)]*np.hanning(int(b*SR)-int(a*SR)); N=1<<18; S=np.abs(np.fft.rfft(s,N)); f=np.fft.rfftfreq(N,1/SR)
    g=np.exp(np.linspace(np.log(lo),np.log(hi),n)); P=np.log(np.interp(g,f,S)+1e-9); return P-P.mean(), np.log(hi/lo)/n
def scale(x,lo,hi):
    E,dl=logspec(x,0.015,0.045,lo,hi*1.6); L,_=logspec(x,0.15,0.30,lo,hi*1.6)
    best=None
    for sh in range(0,int(np.log(1.6)/dl)):
        a=E[sh:sh+int(np.log(hi/lo)/dl)]; b=L[:len(a)]; c=np.corrcoef(a,b)[0,1]
        if best is None or c>best[0]: best=(c,sh)
    return 1200*best[1]*dl/np.log(2)
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=len(m['layers']); out=[]
    for v in (1,3,5,7):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(f'models/{d}.json',variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
        l=m['layers'][v-1]; F=np.array(l['freq']);A=np.array(l['amp']);D=np.array(l['decay']); f0=F[np.argmax(np.where(F<600,A**2/np.maximum(D,.3),0))]
        r=[(scale(x,a*f0,b*f0),scale(y,a*f0,b*f0)) for a,b in ((0.85,1.3),(2,5),(5,15))]
        out.append('v%d '%v+' '.join('%.0f/%.0f'%q for q in r))
    print(d[4:],' | '.join(out),flush=True)
