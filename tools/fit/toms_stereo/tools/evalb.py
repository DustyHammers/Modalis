"""Engine render vs recording per layer: 1/3-octave band levels in time windows (dB, render - recording),
both normalised to the recording's total energy in 0-300 ms."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import butter, sosfiltfilt
EDG=[40*2**(k/3) for k in range(0,28)]; EDG=[e for e in EDG if e<16000]
BANDS=list(zip(EDG[:-1],EDG[1:]))
WIN=[(0.0,0.02),(0.02,0.1),(0.1,0.3),(0.3,1.0),(1.0,2.5)]
def levels(y):
    out=np.zeros((len(BANDS),len(WIN)))
    for i,(lo,hi) in enumerate(BANDS):
        s=sosfiltfilt(butter(3,[lo,hi],'band',fs=SR,output='sos'),y)
        for k,(a,b) in enumerate(WIN):
            seg=s[int(a*SR):int(b*SR)]; out[i,k]=10*np.log10(np.mean(seg**2)+1e-20) if len(seg) else -200
    return out
def evaluate(path, drum, verbose=True, layers=None):
    m=json.load(open(path)); nl=len(m['layers']); res=[]
    for v in (layers or range(1,nl+1)):
        x,_=sf.read(f'/home/claude/work/tomredo/wav/{drum}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(path,vel_range_db=0); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)); y=y[onset(y):][:len(x)]
        y=np.r_[y,np.zeros(len(x)-len(y))]
        g=np.sqrt(np.sum(x[:int(0.3*SR)]**2)/np.sum(y[:int(0.3*SR)]**2)); y=y*g
        Lx=levels(x); Ly=levels(y); ref=Lx.max(); ok=Lx>ref-50
        err=np.where(ok,Ly-Lx,np.nan)
        res.append(err)
        if verbose:
            med=[np.nanmedian(np.abs(err[:,k])) for k in range(len(WIN))]
            print('%s v%d  median |dB| per window: %s'%(drum,v,' '.join('%.1f'%q for q in med)),flush=True)
    return res
if __name__=='__main__':
    for d in sys.argv[1:]:
        evaluate(f'/home/claude/work/tomredo/models/{d}.json',d)
