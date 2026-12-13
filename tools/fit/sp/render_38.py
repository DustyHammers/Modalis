import sys,numpy as np,soundfile as sf; sys.path.insert(0,'/home/claude/work')
import engine as N
SR=44100
T=[('tom 1 (10")','models/TOM_729_SPtom1_DRY7S.json','head'),('tom 3 (13")','models/TOM_731_SPtom3_DRY7S.json','head'),('tom 6 (18" floor)','models/TOM_734_SPtom6_DRY7S.json','head'),
   ('snare 2 head','models/SNRE_722_SPsnare2_shared.json','head'),('snare 2 rim shot','models/SNRE_722_SPsnare2_shared.json','rim'),('kick 705','models/KICK_705_SPkick2_DRY7S.json','head'),('gong drum','models/TOM_735_SPgongtom1_DRY7S.json','head')]
seq=[];t=0;lines=['Engine only, velocity range 24 dB. Uneven lug tension (test setting lug_detune; fundamental stays in tune, overtones split and beat).','Each drum: 2 hits (vel 0.6, 1.0) at lug_detune 0 (as now), then 0.5, then 1.0 (1 = 5 % RMS tension error between lugs).','']
for name,p,art in T:
    lines.append(f'{t:6.2f}s  {name}: lug_detune 0 / 0.5 / 1.0')
    for lug in (0.0,0.5,1.0):
        d=N.ModalDrum(p,vel_range_db=24,lug_detune=lug); k=N.Kit({'d':d},snare_buzz=0)
        y=k.sequence([(0,'d',0.6,art),(1.1,'d',1.0,art)],2.3); f=int(.1*SR); y[-f:]*=np.linspace(1,0,f); seq+=[y,np.zeros(int(0.25*SR))]; t+=len(y)/SR+0.25
    seq.append(np.zeros(int(0.5*SR))); t+=0.5
M={'kick':'models/KICK_705_SPkick2_DRY7S.json','sn':'models/SNRE_722_SPsnare2_shared.json','t1':'models/TOM_729_SPtom1_DRY7S.json','t3':'models/TOM_731_SPtom3_DRY7S.json','t5':'models/TOM_733_SPtom5_DRY7S.json','t6':'models/TOM_734_SPtom6_DRY7S.json'}
s16=60/96/4
ev=[(0,'kick',0.9),(4,'sn',0.9),(8,'kick',0.85),(10,'kick',0.6),(12,'sn',0.9),(16,'kick',0.9),(20,'sn',0.9),(24,'t1',0.85),(25,'t1',0.6),(26,'t3',0.85),(27,'t3',0.6),(28,'t5',0.9),(29,'t5',0.6),(30,'t6',0.95),(31,'t6',0.7),(32,'kick',0.95),(32,'t6',0.9)]
for lug in (0.0,1.0):
    lines.append(f'{t:6.2f}s  kit groove + fill, all drums at lug_detune {lug}')
    k=N.Kit({kk:N.ModalDrum(p,vel_range_db=24,lug_detune=lug) for kk,p in M.items()},snare_buzz=0.5)
    y=k.sequence([(st*s16,)+e[1:] if False else (st*s16,d,v) for st,d,v in ev],33*s16+1.8); seq+=[y,np.zeros(int(0.6*SR))]; t+=len(y)/SR+0.6
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/38_uneven_lug_tension.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/38_uneven_lug_tension.txt','w').write('\n'.join(lines))
print('\n'.join(lines),'nan' if np.isnan(y).any() else 'ok')
