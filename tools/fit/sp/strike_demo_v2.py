import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR, PARAMS
from modal import onset
M=lambda d,**k: ModalDrum(f'models/{d}.json',vel_range_db=0,**k)
gap=np.zeros(int(0.25*SR)); big=np.zeros(int(0.7*SR))
def hit(d,dur,v=0.83,**k):
    m=M(d,**k); m.strike(v); y=m.render(int(dur*SR)); f=int(0.08*SR); y[-f:]*=np.linspace(1,0,f); return y
def write(name,sections):
    seq=[];lines=[];t=0
    for label,clips in sections:
        lines.append(f'{t:7.2f}s  {label}')
        for c in clips: seq+=[c,gap]; t+=(len(c)+len(gap))/SR
        seq.append(big); t+=len(big)/SR
    y=np.concatenate(seq); y*=0.89/np.abs(y).max()
    sf.write(f'out/{name}.wav',y.astype(np.float32),SR,subtype='PCM_16'); open(f'out/{name}.txt','w').write('\n'.join(lines))
    print(name,round(len(y)/SR,1),'s'); print('\n'.join(lines))
R=(0.0,0.35,0.6,0.85)
write('08b_strike_position_v2',[(f'{d}: strike at r = '+' / '.join(map(str,R))+'  (0 centre, 0.35 = as sampled, 0.85 near rim)',
        [hit(d,dur,strike_pos=r) for r in R]) for d,dur in
        (('TOM_732_SPtom4_DRY7S',2.2),('TOM_729_SPtom1_DRY7S',1.8),('SNRE_722_SPsnare2_DRY7S',1.2),('TOM_735_SPgongtom1_DRY7S',1.8),('TOM_737_SPoctoban2_DRY7S',1.2))])
raise SystemExit
