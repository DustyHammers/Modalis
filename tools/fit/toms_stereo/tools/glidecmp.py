"""Engine (exact layer velocity, no variation) against the recording, per layer: the fundamental's pitch (cents from
its settled value) at fixed times, and the tail's beating (dB ripple of the main band's envelope, 0.5-2.5 s)."""
import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.ndimage import uniform_filter1d
TS=[0.005,0.01,0.02,0.04,0.08,0.15,0.3,0.6,1.2]
def track(x,fm):
    sos=butter(3,[fm*0.80,fm*1.35],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,x))
    inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi),int(2*SR/fm)); return inst
def ripple(x,fm):
    sos=butter(3,[fm*0.9,fm*1.12],'band',fs=SR,output='sos'); e=20*np.log10(np.abs(hilbert(sosfiltfilt(sos,x)))+1e-9)
    s=e[int(0.5*SR):int(2.5*SR)]; t=np.arange(len(s)); s=s-np.polyval(np.polyfit(t,s,2),t); return np.std(s)
if __name__=="__main__":
  for d in sys.argv[1:]:
      m=json.load(open(f'models/{d}.json')); nl=len(m['layers'])
      for v in range(1,nl+1):
          x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
          e=ModalDrum(f'models/{d}.json',variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
          l=m['layers'][v-1]; F=np.array(l['freq']);A=np.array(l['amp']);D=np.array(l['decay']); fm=F[np.argmax(np.where(F<600,A**2/np.maximum(D,.3),0))]
          tx=track(x,fm); ty=track(y,fm); ref=np.median(tx[int(1.5*SR):int(2.5*SR)])
          c=lambda tr,t: 1200*np.log2(np.median(tr[int(t*SR)-20:int(t*SR)+20])/ref)
          print(d[4:],'v%d'%v,'rec',' '.join('%5.0f'%c(tx,t) for t in TS),'| mdl',' '.join('%5.0f'%c(ty,t) for t in TS),'| ripple rec %.1f mdl %.1f'%(ripple(x,fm),ripple(y,fm)),flush=True)
