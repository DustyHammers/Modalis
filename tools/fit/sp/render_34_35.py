import sys,numpy as np,soundfile as sf; sys.path.insert(0,'/home/claude/work')
import engine as N
SR=44100
def drum(p,on): return N.ModalDrum(p,restrike_damp=on,variation=on,vel_range_db=24)
def seq_one(p,on,times,vels,dur,art='head'):
    k=N.Kit({'d':drum(p,on)},snare_buzz=0); return k.sequence([(t,'d',v,art) for t,v in zip(times,vels)],dur)
# ---------- 34: repeated notes + rolls, before/after ----------
tests=[('tom 3, 8 repeated notes at velocity 0.7','models/TOM_731_SPtom3_DRY7S.json',[i*0.3 for i in range(8)],[0.7]*8,3.0),
       ('snare 2, 8 repeated notes at velocity 0.6','models/SNRE_722_SPsnare2_shared.json',[i*0.25 for i in range(8)],[0.6]*8,2.5),
       ('snare 2, 16th-note roll, crescendo','models/SNRE_722_SPsnare2_shared.json',[i*0.075 for i in range(24)],list(np.linspace(0.3,0.95,24)),2.6),
       ('kick 705, 8 repeated notes at velocity 0.8','models/KICK_705_SPkick2_DRY7S.json',[i*0.3 for i in range(8)],[0.8]*8,3.0),
       ('tom 4, fast 16ths at velocity 0.75','models/TOM_732_SPtom4_DRY7S.json',[i*0.09 for i in range(12)],[0.75]*12,2.4),
       ('octoban 2, 8 repeated notes at velocity 0.7','models/TOM_737_SPoctoban2_DRY7S.json',[i*0.2 for i in range(8)],[0.7]*8,2.2)]
seq=[];t=0;lines=['Engine only, velocity range 24 dB. Each test: BEFORE (current engine: identical hits, no re-strike damping) then AFTER (hit-to-hit variation + re-strike damping, hardwired).','']
for name,p,tt,vv,dur in tests:
    for tag,on in (('BEFORE',False),('AFTER',True)):
        lines.append(f'{t:6.2f}s  {name}: {tag}')
        y=seq_one(p,on,tt,vv,dur); f=int(.1*SR); y[-f:]*=np.linspace(1,0,f); seq+= [y,np.zeros(int(0.5*SR))]; t+=dur+0.5
    seq.append(np.zeros(int(0.5*SR))); t+=0.5
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/34_variation_and_restrike_damping.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/34_variation_and_restrike_damping.txt','w').write('\n'.join(lines)); print('\n'.join(lines))
# ---------- 35: sympathetic snare buzz ----------
M={'kick':'models/KICK_705_SPkick2_DRY7S.json','t1':'models/TOM_729_SPtom1_DRY7S.json','t2':'models/TOM_730_SPtom2_DRY7S.json','t3':'models/TOM_731_SPtom3_DRY7S.json',
   't5':'models/TOM_733_SPtom5_DRY7S.json','t6':'models/TOM_734_SPtom6_DRY7S.json','sn':'models/SNRE_722_SPsnare2_shared.json'}
bpm=100; s16=60/bpm/4
fill=[(0,'kick',0.9),(2,'t1',0.85),(3,'t1',0.6),(4,'t2',0.85),(5,'t2',0.6),(6,'t3',0.85),(7,'t3',0.6),(8,'t5',0.9),(9,'t5',0.6),(10,'t6',0.95),(11,'t6',0.6),(12,'kick',0.9),(14,'kick',0.8)]
groove=[(0,'kick',0.9),(4,'sn',0.9),(6,'kick',0.7),(8,'kick',0.9),(10,'sn',0.25),(12,'sn',0.9),(14,'t1',0.7),(15,'t2',0.7)]
def kitseq(b,pat,bars):
    k=N.Kit({kk:N.ModalDrum(p,vel_range_db=24) for kk,p in M.items()},snare_buzz=b)
    ev=[((bar*16+st)*s16,d,v) for bar in range(bars) for st,d,v in pat]
    return k.sequence(ev,bars*16*s16+1.5)
seq=[];t=0;lines=['Engine only, with variation + re-strike damping. Kit: kick 705, toms 1/2/3/5/6, snare 2 (snare not played in the fills).','New kit parameter snare_buzz: sympathetic snare buzz from the other drums.','']
for b in (0.0,0.5,1.0):
    lines.append(f'{t:6.2f}s  tom fill + kick, 2 bars, snare_buzz = {b}'); y=kitseq(b,fill,2); seq+=[y,np.zeros(int(0.6*SR))]; t+=len(y)/SR+0.6
for b in (0.0,0.5):
    lines.append(f'{t:6.2f}s  groove with snare, 4 bars, snare_buzz = {b}'); y=kitseq(b,groove,4); seq+=[y,np.zeros(int(0.6*SR))]; t+=len(y)/SR+0.6
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/35_snare_buzz.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/35_snare_buzz.txt','w').write('\n'.join(lines)); print('\n'.join(lines))
