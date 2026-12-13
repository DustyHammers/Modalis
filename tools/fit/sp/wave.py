import numpy as np, soundfile as sf, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
fs=['wav/TOM_732_SPtom4_DRY7S_v7.wav','wav/KICK_707_SPkick2_DRY7S_v7.wav','wav/SNRE_722_SPsnare2_DRY7S_v7.wav']
fig,ax=plt.subplots(3,2,figsize=(18,10))
for i,f in enumerate(fs):
    x,sr=sf.read(f); t=np.arange(len(x))/sr*1000
    ax[i,0].plot(t,x,lw=.5); ax[i,0].set_title(f)
    ax[i,1].plot(t[:int(.03*sr)],x[:int(.03*sr)],lw=.8)
plt.tight_layout(); plt.savefig('wave.png',dpi=55)
