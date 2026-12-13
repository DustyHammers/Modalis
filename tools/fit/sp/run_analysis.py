import sys, glob, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work'); from modal import *
def full(f, verbose=True):
    x,sr=sf.read(f); t0=onset(x)
    f0=fundamental(x,t0); finf,g,tau=glide_fit(x,t0,f0)
    use_warp=g>0.015
    if use_warp:
        xu=dewarp(x,t0,g,tau); xu=np.r_[np.zeros(t0),xu]
    else: xu=x; g=0.0
    _,M=analyze(xu)
    yu=synth(M,len(xu),t0)
    y=np.r_[np.zeros(t0),rewarp(yu[t0:],len(x)-t0,g,tau)] if use_warp else yu
    r=x-y
    snr=10*np.log10(np.sum(x**2)/np.sum(r**2))
    if verbose:
        print(f.split('/')[-1],'f0=%.2f glide g=%.3f tau=%.3fs  modes=%d SNR=%.1f dB'%(finf,g,tau,len(M),snr))
    return dict(t0=t0,f0=finf,glide=g,tau=tau,M=M,snr=snr,y=y,x=x)
if __name__=='__main__':
    for f in sys.argv[1:]:
        R=full(f)
