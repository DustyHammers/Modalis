"""Resonances in a rim shot model that the recording doesn't have: the late spectrum (0.15-0.9 s) of the model's
hit against the recording's, level-matched over 0-100 ms; peaks where the model is >= 10 dB above the recording."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype'); sys.path.insert(0,'/home/claude/work')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import find_peaks
from scipy.ndimage import maximum_filter1d
def spec(y): s=y[int(.15*SR):int(.9*SR)]; N=1<<16; return 20*np.log10(np.abs(np.fft.rfft(s*np.hanning(len(s)),N))+1e-9), np.fft.rfftfreq(N,1/SR)
for spec_ in sys.argv[1:]:
    model, wav, v = spec_.split('@'); v=float(v)
    x,_=sf.read(wav); x=x[onset(x):]
    e=ModalDrum(model,vel_range_db=0,variation=False); e.strike(v,art='rim'); y=e.render(int(1.0*SR)); y=y[onset(y):]
    y*=np.sqrt(np.sum(x[:int(.1*SR)]**2)/np.sum(y[:int(.1*SR)]**2))
    X,f=spec(x); Y,_=spec(y); Xs=maximum_filter1d(X,9)   # recording's level near each frequency (+-6 Hz)
    m=(f>100)&(f<10000); pk,_=find_peaks(Y*m,prominence=8,distance=8)
    ex=[(f[p],Y[p]-Xs[p],Y[p]-Y[m].max()) for p in pk if Y[p]-Xs[p]>=10 and Y[p]>Y[m].max()-45]
    ex.sort(key=lambda r:-r[1])
    print(model.split('/')[-2]+'/'+model.split('/')[-1][:18], 'v%.2f'%v, '%d extra resonances (Hz: dB over rec, level):'%len(ex), ' '.join('%.0f:+%.0f(%.0f)'%r for r in ex[:14]))
