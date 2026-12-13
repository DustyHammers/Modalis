import sys, os, glob, numpy as np, soundfile as sf
from scipy.signal import find_peaks
d=sys.argv[1]
def bandE(X,f,a,b): return 10*np.log10(np.sum(X[(f>=a)&(f<b)]**2)+1e-30)
for f in sorted(glob.glob(os.path.join(d,'*.wav')), key=lambda s:s.lower()):
    x,sr=sf.read(f,always_2d=True); m=x.mean(1)
    i0=np.argmax(np.abs(m)>np.abs(m).max()*0.05)
    out=[]
    for (t0,t1) in [(0.03,0.30),(0.30,0.80)]:
        seg=m[i0+int(t0*sr):i0+int(t1*sr)]
        seg=seg*np.hanning(len(seg)); N=1<<18
        X=np.abs(np.fft.rfft(seg,N)); fr=np.fft.rfftfreq(N,1/sr)
        Xd=20*np.log10(X/X.max()+1e-12)
        sel=(fr>80)&(fr<1500)
        pk,_=find_peaks(Xd[sel],height=-30,distance=int(8/(fr[1])))
        fs=fr[sel][pk]; hs=Xd[sel][pk]
        order=np.argsort(-hs)[:7]
        pks=" ".join(f"{fs[i]:.0f}({hs[i]:.0f})" for i in sorted(order,key=lambda i:fs[i]))
        hf=bandE(X,fr,3000,12000)-bandE(X,fr,80,1500)
        out.append(f"[{t0:.2f}-{t1:.2f}s] HF/LF {hf:5.1f}dB  pk: {pks}")
    print(os.path.basename(f)); [print("   ",o) for o in out]
