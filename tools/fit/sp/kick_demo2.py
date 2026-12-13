import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
ks=[('KICK_705_SPkick2_DRY7S','kick 705'),('KICK_707_SPkick2_DRY7S','kick 707'),('KICK_709_SPkick3_DRY7S','kick 709')]
seq=[]; lines=['Bass drums after the soft-hit fix, engine only, defaults, velocity range 24 dB.','']; t=0
for d,name in ks:
    lines.append(f'{t:6.2f}s  {name}: velocity sweep 0.05 -> 1.0 (12 hits, 0.9 s apart)')
    for v in np.linspace(0.05,1,12):
        m=ModalDrum(f'models/{d}.json',vel_range_db=24); m.strike(float(v)); y=m.render(int(0.9*SR)); f=int(.08*SR); y[-f:]*=np.linspace(1,0,f); seq.append(y); t+=0.9
    seq.append(np.zeros(int(0.6*SR))); t+=0.6
    lines.append(f'{t:6.2f}s  {name}: soft hits only, vel 0.1 / 0.2 / 0.3 / 0.4 (1.2 s apart)')
    for v in (0.1,0.2,0.3,0.4):
        m=ModalDrum(f'models/{d}.json',vel_range_db=24); m.strike(v); y=m.render(int(1.2*SR)); f=int(.1*SR); y[-f:]*=np.linspace(1,0,f); seq.append(y); t+=1.2
    seq.append(np.zeros(int(0.9*SR))); t+=0.9
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/20_kicks_soft_hit_fix.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/20_kicks_soft_hit_fix.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
