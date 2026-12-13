import sys; sys.path.insert(0,'.')
import numpy as np, soundfile as sf, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy.signal import stft
from engine import ModalDrum, SR
from modal import onset
cases=[('KICK_707_SPkick2_DRY7S',1),('TOM_732_SPtom4_DRY7S',1),('SNRE_722_SPsnare2_DRY7S',1),('TOM_735_SPgongtom1_DRY7S',1),('SNRE_724_SPsnare3_DRY7S',1)]
fig,ax=plt.subplots(len(cases),3,figsize=(24,4.2*len(cases)))
for i,(d,v) in enumerate(cases):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
    m=ModalDrum(f'models/{d}.json',vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(x))
    y*=np.sqrt(np.mean(x[:13000]**2)/np.mean(y[:13000]**2))
    n=int(.12*SR); ax[i,0].plot(x[:n],'b',lw=.6); ax[i,0].plot(y[:n],'r',lw=.6,alpha=.8); ax[i,0].set_title(d)
    for j,s in ((1,x),(2,y)):
        fr,t,Z=stft(s,SR,nperseg=2048,noverlap=2048-256,nfft=8192); S=20*np.log10(np.abs(Z)+1e-9)
        ax[i,j].pcolormesh(t,fr,S,vmin=-110,vmax=-20,shading='auto',cmap='magma'); ax[i,j].set_yscale('log'); ax[i,j].set_ylim(30,16000); ax[i,j].set_xlim(0,1.2)
        ax[i,j].set_title(['','original','engine'][j])
plt.tight_layout(); plt.savefig('cmpviz.png',dpi=42)
