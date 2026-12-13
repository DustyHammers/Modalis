import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf
from modal import *
import run_analysis as ra
def snr_parts(x,y,t0):
    r=x-y; a=slice(t0,t0+int(.03*SR)); b=slice(t0+int(.03*SR),None)
    return [10*np.log10(np.sum(x[s]**2)/np.sum(r[s]**2)) for s in (slice(None),a,b)]
for f in sys.argv[1:]:
    x,sr=sf.read(f); t0=onset(x)
    _,M=analyze(x); y0=synth(M,len(x),t0)
    R=ra.full(f,verbose=False)
    print(f.split('/')[-1],'nowarp all/atk/body = %.1f/%.1f/%.1f'%tuple(snr_parts(x,y0,t0)),' warp(g=%.2f) = %.1f/%.1f/%.1f'%(R['glide'],*snr_parts(x,R['y'],t0)))
