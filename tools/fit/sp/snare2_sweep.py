import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
d='models/SNRE_722_SPsnare2_DRY7S.json'
V=np.round(np.linspace(0.05,1.0,16),3); seq=[]; lines=['Snare 2, engine only, current settings (defaults, velocity range 24 dB). 16 hits, velocity 0.05 -> 1.0, one every 1.2 s.','']
for i,v in enumerate(V):
    m=ModalDrum(d,vel_range_db=24); m.strike(float(v)); y=m.render(int(1.2*SR)); f=int(.1*SR); y[-f:]*=np.linspace(1,0,f)
    seq.append(y); lines.append(f'{i*1.2:6.2f}s  hit {i+1:2d}  vel {v:.3f}')
y=np.concatenate(seq+[np.zeros(int(0.3*SR))]); y*=0.89/np.abs(y).max()
sf.write('out/16_snare2_velocity_sweep.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/16_snare2_velocity_sweep.txt','w').write('\n'.join(lines))
print('\n'.join(lines[:3]),'...',lines[-1]); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
