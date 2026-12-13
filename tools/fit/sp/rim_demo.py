import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
R='models/RIM_723_SPsnare2_shot_DRY4S.json'; H='models/SNRE_722_SPsnare2_DRY7S.json'
seq=[]; lines=['Snare 2 rim shot, engine only, default settings, velocity range 24 dB.','']; t=0
V=np.round(np.linspace(0.05,1.0,16),3)
lines.append(f'{t:6.2f}s  rim shot velocity sweep: 16 hits, 0.05 -> 1.0, one every 1.2 s')
for v in V:
    m=ModalDrum(R,vel_range_db=24); m.strike(float(v)); y=m.render(int(1.2*SR)); f=int(.1*SR); y[-f:]*=np.linspace(1,0,f); seq.append(y); t+=1.2
seq.append(np.zeros(int(0.8*SR))); t+=0.8
lines.append(f'{t:6.2f}s  head / rim shot alternating at vel 0.5, 0.75, 1.0 (head model = snare 2 as in render 16)')
for v in (0.5,0.75,1.0):
    for path in (H,R):
        m=ModalDrum(path,vel_range_db=24); m.strike(v); y=m.render(int(0.9*SR)); f=int(.1*SR); y[-f:]*=np.linspace(1,0,f); seq.append(y); t+=0.9
y=np.concatenate(seq+[np.zeros(int(0.3*SR))]); y*=0.89/np.abs(y).max()
sf.write('out/17_snare2_rimshot_engine_only.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/17_snare2_rimshot_engine_only.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
