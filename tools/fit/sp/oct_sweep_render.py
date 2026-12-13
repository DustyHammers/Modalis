import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
D=[('TOM_736_SPoctoban1_DRY7S','octoban 1'),('TOM_737_SPoctoban2_DRY7S','octoban 2'),('TOM_738_SPoctoban3_DRY7S','octoban 3'),('TOM_739_SPoctoban4_DRY7S','octoban 4')]
seq=[]; lines=['Octobans, engine only, existing models (unchanged), defaults, velocity range 24 dB.','']; t=0
for d,name in D:
    lines.append(f'{t:6.2f}s  {name}: velocity sweep 0.05 -> 1.0 (12 hits, 0.9 s apart)')
    for v in np.linspace(0.05,1,12):
        m=ModalDrum(f'models/{d}.json',vel_range_db=24); m.strike(float(v)); y=m.render(int(0.9*SR)); f=int(.08*SR); y[-f:]*=np.linspace(1,0,f); seq.append(y); t+=0.9
    seq.append(np.zeros(int(0.6*SR))); t+=0.6
lines.append(f'{t:6.2f}s  all four, descending run at velocity 0.8, then ascending at 0.5')
for v,order in ((0.8,range(4)),(0.5,range(3,-1,-1))):
    for k in order:
        m=ModalDrum(f'models/{D[k][0]}.json',vel_range_db=24); m.strike(v); y=m.render(int(0.3*SR)); seq.append(y); t+=0.3
seq.append(np.zeros(int(1.0*SR)))
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/21_octobans_engine_only.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/21_octobans_engine_only.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
