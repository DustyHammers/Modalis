import glob, numpy as np, soundfile as sf, matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
from scipy.signal import stft
fs=sorted(glob.glob('wav/*DRY*_v7.wav'))
fs=fs
fig,ax=plt.subplots(5,4,figsize=(20,20)); ax=ax.ravel()
for a,f in zip(ax,fs):
    x,sr=sf.read(f)
    fr,t,Z=stft(x,sr,nperseg=2048,noverlap=2048-128,nfft=8192)
    S=20*np.log10(np.abs(Z)+1e-7); S-=S.max()
    a.pcolormesh(t,fr,S,vmin=-80,vmax=0,shading='auto',cmap='magma'); a.set_yscale('log'); a.set_ylim(30,16000)
    a.set_title(f[4:-4],fontsize=9)
for a in ax[len(fs):]: a.axis('off')
plt.tight_layout(); plt.savefig('spectrograms_v7.png',dpi=60)
