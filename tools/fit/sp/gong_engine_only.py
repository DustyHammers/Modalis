import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
d='models/TOM_735_SPgongtom1_DRY7S.json'
V=(0.2,0.35,0.5,0.65,0.8,0.9,1.0); gap=np.zeros(int(0.25*SR)); seq=[]; lines=['Gong drum, engine only, default settings, velocity range 24 dB. One hit per velocity, each left to ring 5 s.','']; t=0
for v in V:
    m=ModalDrum(d,vel_range_db=24); m.strike(v); y=m.render(int(5.0*SR)); f=int(.3*SR); y[-f:]*=np.linspace(1,0,f)
    lines.append(f'{t:6.2f}s  vel {v}'); seq+=[y,gap]; t+=(len(y)+len(gap))/SR
lines.append(f'{t:6.2f}s  two hard hits 0.6 s apart (vel 1.0), then a soft one')
m=ModalDrum(d,vel_range_db=24); out=[]
for v,dur in ((1.0,0.6),(1.0,0.9),(0.4,5.0)): m.strike(v); out.append(m.render(int(dur*SR)))
y=np.concatenate(out); f=int(.3*SR); y[-f:]*=np.linspace(1,0,f); seq.append(y)
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/14_gong_engine_only.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/14_gong_engine_only.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
