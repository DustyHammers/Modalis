import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
drums=[('TOM_735_SPgongtom1_DRY7S','gong drum',5.0),('TOM_729_SPtom1_DRY7S','tom 1 (10")',2.4),('TOM_731_SPtom3_DRY7S','tom 3 (13")',2.6),
       ('TOM_732_SPtom4_DRY7S','tom 4 (14")',3.6),('TOM_734_SPtom6_DRY7S','tom 6 (18" floor)',3.8)]
V=(0.35,0.65,1.0); gap=np.zeros(int(0.2*SR)); big=np.zeros(int(0.8*SR)); seq=[]; lines=['Engine only, default settings. Each drum: soft / medium / hard (vel 0.35 / 0.65 / 1.0), velocity range 24 dB','']; t=0
for d,name,dur in drums:
    lines.append(f'{t:6.2f}s  {name}')
    for v in V:
        m=ModalDrum(f'models/{d}.json',vel_range_db=24); m.strike(v); y=m.render(int(dur*SR)); f=int(.25*SR); y[-f:]*=np.linspace(1,0,f)
        seq+=[y,gap]; t+=(len(y)+len(gap))/SR
    seq.append(big); t+=len(big)/SR
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/13_engine_only_gong_and_toms.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/13_engine_only_gong_and_toms.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s', 'nan' if np.isnan(y).any() else 'ok')
