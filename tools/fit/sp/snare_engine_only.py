import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
from scipy.signal import butter, sosfiltfilt, hilbert
sn=[('SNRE_720_SPsnare1_DRY7S','snare 1'),('SNRE_722_SPsnare2_DRY7S','snare 2'),('SNRE_724_SPsnare3_DRY7S','snare 3'),('SNRE_725_SPsnare4_DRY7S','snare 4')]
V=(0.35,0.65,1.0); gap=np.zeros(int(0.2*SR)); big=np.zeros(int(0.8*SR)); seq=[]; lines=['Snares, engine only, default settings, velocity range 24 dB. Each: soft / medium / hard (0.35 / 0.65 / 1.0)','']; t=0
for d,name in sn:
    m0=ModalDrum(f'models/{d}.json',vel_range_db=0); m0.strike(0.83); y0=m0.render(3*SR)
    e=np.abs(hilbert(y0)); db=20*np.log10(np.convolve(e,np.ones(441)/441,'same')/e.max()+1e-12); ring=np.argmax(db<-50)/SR
    lines.append(f'{t:6.2f}s  {name}  (main note {m0.f_main:.0f} Hz, rings to -50 dB in {ring:.2f} s)')
    for v in V:
        m=ModalDrum(f'models/{d}.json',vel_range_db=24); m.strike(v); y=m.render(int(1.6*SR)); f=int(.15*SR); y[-f:]*=np.linspace(1,0,f)
        seq+=[y,gap]; t+=(len(y)+len(gap))/SR
    seq.append(big); t+=len(big)/SR
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/15_snares_engine_only.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/15_snares_engine_only.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
