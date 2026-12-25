"""Tom redo experiment (2026-12-20): mono toms with the main pair's tail beating set to what a listener hears on the
stereo recordings (the L and R beat envelopes averaged in power). Per layer, the weaker pole of the pair is scaled
(bisection) until the engine's beating (dB ripple of the main band's envelope, 0.5-2.5 s) equals that target.
Writes models_M/<drum>.json from models/<drum>.json."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import butter, sosfiltfilt, hilbert
def env(x,fm):
    sos=butter(3,[fm*0.9,fm*1.12],'band',fs=SR,output='sos'); return np.abs(hilbert(sosfiltfilt(sos,x)))**2
def rip(p):
    e=10*np.log10(p+1e-18); s=e[int(0.5*SR):int(2.5*SR)]; t=np.arange(len(s)); return float(np.std(s-np.polyval(np.polyfit(t,s,2),t)))
def ears(xl,xr,fm): return rip((env(xl,fm)+env(xr,fm))/2)
def run(drum):
    m=json.load(open(f'models/{drum}.json')); nl=len(m['layers']); os.makedirs('models_M',exist_ok=True); tmp=f'/tmp/mt_{drum}.json'; rep=[]
    for i,l in enumerate(m['layers']):
        v=i+1; F=np.array(l['freq']);A=np.array(l['amp']);D=np.maximum(np.array(l['decay']),.3)
        fm=F[np.argmax(np.where(F<600,A**2/D,0))]; pair=[k for k in np.where((np.abs(np.log(F/fm))<np.log(1.1))&(A>0))[0]]
        xl,_=sf.read(f'wavL/{drum}_v{v}.wav'); xr,_=sf.read(f'wavR/{drum}_v{v}.wav'); o=onset(xl+xr); tgt=ears(xl[o:],xr[o:],fm)
        weak=min(pair,key=lambda k:A[k]) if len(pair)>1 else None
        def mrip(f):
            l['amp']=A.copy().tolist();
            if weak is not None: l['amp'][weak]=float(A[weak]*f)
            json.dump(m,open(tmp,'w')); e=ModalDrum(tmp,vel_range_db=0,variation=False); e.strike(1-i/(nl-1)); y=e.render(int(2.8*SR)); y=y[onset(y):]
            return rip(env(y,fm))
        r1=mrip(1.0); f=1.0
        if weak is not None and r1>tgt:
            lo,hi=0.0,1.0
            for _ in range(9):
                mid=(lo+hi)/2
                if mrip(mid)>tgt: hi=mid
                else: lo=mid
            f=(lo+hi)/2
        mrip(f); rep.append('v%d target %.1f was %.1f -> pole %.0f Hz x%.2f'%(v,tgt,r1,F[weak] if weak is not None else 0,f))
    m['fix']=m.get('fix','')+' + experiment: main pair beating set to the stereo listen (tools/mono_tune.py)'
    json.dump(m,open(f'models_M/{drum}.json','w')); print(drum,' | '.join(rep),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: run(d)
