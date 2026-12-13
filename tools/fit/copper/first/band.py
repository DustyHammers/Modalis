import sys, os, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/roto/tools'); import fit as R
d=sys.argv[1]; lo,hi=float(sys.argv[2]),float(sys.argv[3])
for f in sys.argv[4:]:
    x,sr=sf.read(os.path.join(d,f),always_2d=True); m=x.mean(1); R.SR=sr
    i0=R.onset(m)+int(0.05*sr); y=m[i0:i0+int(0.9*sr)]
    t=np.arange(len(y))/sr; fc=(lo+hi)/2
    from scipy.signal import butter,sosfiltfilt
    bb=y*np.exp(-2j*np.pi*fc*t); sos=butter(6,(hi-lo)/2,fs=sr,output='sos')
    bb=sosfiltfilt(sos,bb.real)+1j*sosfiltfilt(sos,bb.imag); dec=int(sr/(2.5*(hi-lo))); seg=bb[::dec][:1500]
    F,D=R.esprit(seg,sr/dec,10); F=F+fc
    tt=np.arange(len(seg))*dec/sr; E=np.exp((-D[None,:]+2j*np.pi*(F-fc)[None,:])*tt[:,None])
    a=np.abs(np.linalg.lstsq(E,seg,rcond=None)[0])
    ok=(F>lo)&(F<hi)&(D>0.2); ref=np.abs(m).max()
    s=" ".join(f"{F[i]:.0f}Hz({20*np.log10(a[i]/ref):.0f}dB,T60 {6.91/D[i]:.2f}s)" for i in np.argsort(-a) if ok[i] and a[i]>a[ok].max()*0.1)
    print(f"{f:22s} {s}")
