import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
ks=[('KICK_705_SPkick2_DRY7S','kick 705 (file named SPkick1 & SPkick2, header says SPkick2)'),('KICK_707_SPkick2_DRY7S','kick 707 (SPkick2)'),('KICK_709_SPkick3_DRY7S','kick 709 (SPkick3)')]
V=np.round(np.linspace(0.1,1.0,10),2); seq=[]; lines=['Bass drums, engine only, defaults, velocity range 24 dB. 10 hits per pass, velocity 0.1 -> 1.0, one every 0.9 s.','']; t=0
for d,name in ks:
    for tag,path in (('PREVIOUS model',f'models_kick_v2_backup/{d}.json'),('NEW model',f'models/{d}.json')):
        lines.append(f'{t:6.2f}s  {name}: {tag}')
        for v in V:
            m=ModalDrum(path,vel_range_db=24); m.strike(float(v)); y=m.render(int(0.9*SR)); f=int(.08*SR); y[-f:]*=np.linspace(1,0,f); seq.append(y); t+=0.9
        seq.append(np.zeros(int(0.8*SR))); t+=0.8
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/19_kicks_previous_vs_new.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/19_kicks_previous_vs_new.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
