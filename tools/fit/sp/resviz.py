import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy.signal import stft
import run_analysis as ra
fs=sys.argv[1:]
fig,ax=plt.subplots(len(fs),3,figsize=(22,4.5*len(fs)),squeeze=False)
for i,f in enumerate(fs):
    R=ra.full(f,verbose=True); x=R['x']; y=R['y']
    for j,(s,nm) in enumerate(((x,'orig'),(y,'modal'),(x-y,'residual'))):
        fr,t,Z=stft(s,44100,nperseg=2048,noverlap=2048-256,nfft=8192)
        S=20*np.log10(np.abs(Z)+1e-9)
        ax[i,j].pcolormesh(t,fr,S,vmin=-110,vmax=-20,shading='auto',cmap='magma'); ax[i,j].set_yscale('log'); ax[i,j].set_ylim(30,16000); ax[i,j].set_xlim(0,1.0)
        ax[i,j].set_title(f.split('/')[-1]+' '+nm)
plt.tight_layout(); plt.savefig('resviz.png',dpi=45)
