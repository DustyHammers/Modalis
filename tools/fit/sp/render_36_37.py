import sys,numpy as np,soundfile as sf; sys.path.insert(0,'/home/claude/work')
import engine as N
SR=44100
def save(name,seq,lines):
    y=np.concatenate(seq); y*=0.89/np.abs(y).max(); sf.write(f'out/{name}.wav',y.astype(np.float32),SR,subtype='PCM_16'); open(f'out/{name}.txt','w').write('\n'.join(lines)); print('\n'.join(lines),'| nan' if np.isnan(y).any() else '| ok')
# ---- 36: side sticks ----
S=[('1','SNRE_720_SPsnare1_shared','from snare 1 side-stick data'),('2','SNRE_722_SPsnare2_shared','derived from snare 1 (no source samples)'),
   ('3','SNRE_724_SPsnare3_shared','from snare 3 side-stick data'),('4','SNRE_725_SPsnare4_shared','derived from snare 3 (no source samples)')]
bpm=92; s16=60/bpm/4
pat=[(0,'kick',0.85),(4,'sn',0.85,'side'),(7,'kick',0.6),(8,'kick',0.85),(12,'sn',0.85,'side'),(14,'sn',0.5,'side')]
seq=[];t=0;lines=['Engine only, velocity range 24 dB. Side sticks (new third articulation on each shared snare model: head / rim shot / side stick).','']
for s,d,note in S:
    lines.append(f'{t:6.2f}s  snare {s} side stick ({note}): 8 hits, velocity 0.2 -> 1.0, 0.6 s apart')
    k=N.Kit({'sn':N.ModalDrum(f'models/{d}.json',vel_range_db=24)},snare_buzz=0); y=k.sequence([(i*0.6,'sn',v,'side') for i,v in enumerate(np.linspace(0.2,1,8))],8*0.6+0.4); seq+=[y,np.zeros(int(0.4*SR))]; t+=len(y)/SR+0.4
    lines.append(f'{t:6.2f}s  snare {s}: cross-stick groove with kick 705, 2 bars, then the same groove with rim shots and head hits')
    ev=[]
    for bar in range(2):
        for e in pat: ev.append(((bar*16+e[0])*s16,)+e[1:])
    for bar in range(2,4):
        ev+= [((bar*16+0)*s16,'kick',0.85),((bar*16+4)*s16,'sn',0.95,'rim'),((bar*16+8)*s16,'kick',0.85),((bar*16+10)*s16,'sn',0.3,'head'),((bar*16+12)*s16,'sn',0.95,'rim')]
    k=N.Kit({'sn':N.ModalDrum(f'models/{d}.json',vel_range_db=24),'kick':N.ModalDrum('models/KICK_705_SPkick2_DRY7S.json',vel_range_db=24)},snare_buzz=0.5)
    y=k.sequence(ev,64*s16+1.2); seq+=[y,np.zeros(int(0.8*SR))]; t+=len(y)/SR+0.8
save('36_snare_side_sticks',seq,lines)
# ---- 37: tom rim shots ----
T=[('tom 1 (10")','TOM_729_SPtom1_DRY7S'),('tom 2 (12")','TOM_730_SPtom2_DRY7S'),('tom 3 (13")','TOM_731_SPtom3_DRY7S'),('tom 4 (14")','TOM_732_SPtom4_DRY7S'),('tom 5 (16" floor)','TOM_733_SPtom5_DRY7S'),('tom 6 (18" floor)','TOM_734_SPtom6_DRY7S')]
seq=[];t=0;lines=['Engine only, velocity range 24 dB. Tom rim shots: SYNTHESIZED (no source samples) - head struck near the edge + hoop/shell partials + hoop crack, scaled to each tom.','Each tom: head / rim shot pairs at velocity 0.45, 0.7, 1.0 (0.7 s apart).','']
for name,d in T:
    lines.append(f'{t:6.2f}s  {name}')
    ev=[]; tt=0
    for v in (0.45,0.7,1.0):
        ev+=[(tt,'d',v,'head'),(tt+0.7,'d',v,'rim')]; tt+=1.4
    k=N.Kit({'d':N.ModalDrum(f'models/{d}.json',vel_range_db=24)},snare_buzz=0); y=k.sequence(ev,tt+0.6); seq+=[y,np.zeros(int(0.5*SR))]; t+=len(y)/SR+0.5
lines.append(f'{t:6.2f}s  fill across all six toms mixing head hits and rim shots (accents = rim), kick + snare 2, 2 bars at 100 bpm')
s16=60/100/4; M={'kick':'models/KICK_705_SPkick2_DRY7S.json','sn':'models/SNRE_722_SPsnare2_shared.json'}
for i,(_,d) in enumerate(T): M[f't{i+1}']=f'models/{d}.json'
k=N.Kit({kk:N.ModalDrum(p,vel_range_db=24) for kk,p in M.items()},snare_buzz=0.5)
ev=[(0,'kick',0.9),(0,'t1',0.95,'rim'),(1*s16,'t1',0.5),(2*s16,'t2',0.6),(3*s16,'t2',0.95,'rim'),(4*s16,'t3',0.6),(5*s16,'t3',0.5),(6*s16,'t4',0.95,'rim'),(7*s16,'t4',0.55),
    (8*s16,'kick',0.85),(8*s16,'t5',0.95,'rim'),(9*s16,'t5',0.55),(10*s16,'t5',0.6),(11*s16,'t6',0.6),(12*s16,'t6',0.95,'rim'),(13*s16,'t6',0.55),(14*s16,'sn',0.95,'rim'),(15*s16,'sn',0.95,'rim'),
    (16*s16,'kick',0.95),(16*s16,'t6',1.0,'rim'),(20*s16,'sn',0.9),(24*s16,'kick',0.9),(28*s16,'sn',0.9)]
y=k.sequence(ev,32*s16+1.5); seq+=[y]
save('37_tom_rim_shots',seq,lines)
