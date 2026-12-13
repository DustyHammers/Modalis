import sys, os, glob, numpy as np, soundfile as sf
from scipy.signal import find_peaks
d=sys.argv[1]
for f in sys.argv[2:]:
    x,sr=sf.read(os.path.join(d,f),always_2d=True); m=x.mean(1)
    i0=np.argmax(np.abs(m)>np.abs(m).max()*0.05)
    for t0,t1 in [(0.6,1.1),(len(m)/sr-0.35,len(m)/sr)]:
        a=i0+int(t0*sr) if t0<1.2 else int(t0*sr); seg=m[a:a+int((t1-t0)*sr)]
        lvl=20*np.log10(np.sqrt(np.mean(seg**2))/np.abs(m).max())
        w=seg*np.hanning(len(seg)); N=1<<18; X=np.abs(np.fft.rfft(w,N)); fr=np.fft.rfftfreq(N,1/sr)
        Xd=20*np.log10(X/X.max()+1e-12); sel=(fr>30)&(fr<3000)
        pk,_=find_peaks(Xd[sel],height=-24,distance=int(5/fr[1]))
        o=np.argsort(-Xd[sel][pk])[:8]
        print(f"{f:22s} {t0:4.2f}-{t1:4.2f}s rms {lvl:6.1f}dB re peak:", " ".join(f"{fr[sel][pk][i]:.1f}({Xd[sel][pk][i]:.0f})" for i in sorted(o,key=lambda i:fr[sel][pk][i])))
