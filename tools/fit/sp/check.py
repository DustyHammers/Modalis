import glob, numpy as np, soundfile as sf
from scipy.signal import welch
for f in sorted(glob.glob('wav/*DRY*_v*.wav')):
    x,sr=sf.read(f)
    fr,P=welch(x,sr,nperseg=2048); c=(fr*P).sum()/P.sum()
    hf=P[fr>16000].sum()/P.sum()
    tail=np.sqrt(np.mean(x[-256:]**2)); head=np.sqrt(np.mean(x[:2048]**2))
    print(f'{f[4:]:38s} centroid={c:6.0f}Hz hf>16k={hf:.1e} tail/head={20*np.log10(tail/head+1e-12):6.1f}dB')
