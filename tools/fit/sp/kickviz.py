import numpy as np, soundfile as sf, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy.signal import stft, hilbert, butter, sosfiltfilt
fs=['wav/KICK_707_SPkick2_DRY7S_v1.wav','wav/KICK_707_SPkick2_DRY7S_v4.wav','wav/KICK_707_SPkick2_DRY7S_v7.wav','wav/KICK_709_SPkick3_DRY7S_v7.wav','wav/TOM_732_SPtom4_DRY7S_v7.wav','wav/SNRE_722_SPsnare2_DRY7S_v7.wav']
fig,ax=plt.subplots(len(fs),3,figsize=(22,4*len(fs)))
for i,f in enumerate(fs):
    x,sr=sf.read(f); t=np.arange(len(x))/sr
    ax[i,0].plot(t[:int(.25*sr)],x[:int(.25*sr)],lw=.6); ax[i,0].set_title(f)
    fr,tt,Z=stft(x,sr,nperseg=4096,noverlap=4096-256,nfft=16384)
    S=20*np.log10(np.abs(Z)+1e-9); S-=S.max()
    ax[i,1].pcolormesh(tt,fr,S,vmin=-70,vmax=0,shading='auto',cmap='magma'); ax[i,1].set_ylim(20,400)
    # inst freq of lowest strong partial
    P=np.abs(Z).mean(1); k=np.argmax(P*(fr>25)); f0=fr[k]
    sos=butter(4,[f0*0.6,f0*1.5],'band',fs=sr,output='sos'); y=sosfiltfilt(sos,x)
    a=hilbert(y); inst=np.diff(np.unwrap(np.angle(a)))*sr/2/np.pi
    from scipy.ndimage import uniform_filter1d
    ax[i,2].plot(t[1:],uniform_filter1d(inst,401)); ax[i,2].set_ylim(f0*0.6,f0*1.5); ax[i,2].set_title('inst f around %.1f Hz'%f0)
    ax2=ax[i,2].twinx(); ax2.plot(t,20*np.log10(np.abs(a)+1e-9),color='r',lw=.5)
plt.tight_layout(); plt.savefig('kickviz.png',dpi=45)
