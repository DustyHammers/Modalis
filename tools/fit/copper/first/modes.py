import sys, os, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/roto/tools')
import fit as R
def analyse(path, fmax=2500, t0=0.004, dur=1.0):
    x,sr=sf.read(path,always_2d=True); m=x.mean(1)
    R.SR=sr
    i0=R.onset(m)+int(t0*sr); y=m[i0:i0+int(dur*sr)]
    F,D=R.subband_modes(y,60,fmax)
    o=np.argsort(F);F,D=F[o],D[o]
    n=int(0.6*sr); t=np.arange(n)/sr
    E=np.exp((-D[None,:]+2j*np.pi*F[None,:])*t[:,None]); M=np.concatenate([E.real,-E.imag],1)
    c=np.linalg.lstsq(M,y[:n],rcond=None)[0]; a=np.abs(c[:len(F)]+1j*c[len(F):])
    en=a**2/(2*np.maximum(D,0.5))
    idx=np.argsort(-en)[:16]
    tot=en.sum()
    print(os.path.basename(path))
    for i in sorted(idx,key=lambda i:F[i]):
        print(f"   {F[i]:7.1f} Hz  amp {20*np.log10(a[i]/a.max()):6.1f} dB  T60 {6.91/D[i]:5.2f}s  energy {100*en[i]/tot:5.1f}%")
d=sys.argv[1]
for f in sys.argv[2:]: analyse(os.path.join(d,f))
