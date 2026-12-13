import sys, os, glob, numpy as np, soundfile as sf
d=sys.argv[1]
for f in sorted(glob.glob(os.path.join(d,'*.wav')), key=lambda s:s.lower()):
    x,sr=sf.read(f,always_2d=True); info=sf.info(f)
    m=x.mean(1); pk=np.abs(x).max()
    i0=np.argmax(np.abs(m)>pk*0.05)
    # length until -60 dB of peak (100ms rms)
    e=np.convolve(m**2,np.ones(int(sr*0.01))/int(sr*0.01),'same')
    db=10*np.log10(e/e.max()+1e-20)
    end=np.where(db>-60)[0][-1]
    corr=np.corrcoef(x[:,0],x[:,1])[0,1] if x.shape[1]>1 else 1
    print(f"{os.path.basename(f):28s} sr={sr} ch={x.shape[1]} {info.subtype:7s} len={len(x)/sr:5.2f}s pk={20*np.log10(pk):6.1f}dB on={i0/sr*1000:6.1f}ms -60dB@{(end-i0)/sr:5.2f}s LRcorr={corr:.3f}")
