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
write('08_strike_position',[(f'{d}: strike at r = '+' / '.join(map(str,R))+'  (0 centre, 0.35 = as sampled, 0.85 near rim)',
        [hit(d,dur,strike_pos=r) for r in R]) for d,dur in
        (('TOM_732_SPtom4_DRY7S',2.2),('TOM_729_SPtom1_DRY7S',1.8),('SNRE_722_SPsnare2_DRY7S',1.2),('KICK_707_SPkick2_DRY7S',1.0),('TOM_735_SPgongtom1_DRY7S',1.8))])
x,_=sf.read('wav/TOM_734_SPtom6_DRY7S_v2.wav'); x=x[onset(x):onset(x)+int(2.4*SR)]; x=x*np.sqrt(np.mean(hit('TOM_729_SPtom1_DRY7S',2.4,size_in=18)[:13000]**2)/np.mean(x[:13000]**2))
write('09_drum_size',[
  ('tom1 model (10") resized to 10 / 13 / 16 / 18 / 20 in, same head tension',[hit('TOM_729_SPtom1_DRY7S',2.4,size_in=s_) for s_ in (10,13,16,18,20)]),
  ('reference: tom1 resized to 18" -> real 18" floor tom sample (tuned ~7 st lower than "same tension") -> tom1 at 18" tune -7 st',
     [hit('TOM_729_SPtom1_DRY7S',2.4,size_in=18),x,hit('TOM_729_SPtom1_DRY7S',2.4,size_in=18,tune_semi=-7)]),
  ('kick (22") at 18 / 22 / 26 in',[hit('KICK_707_SPkick2_DRY7S',1.4,size_in=s_) for s_ in (18,22,26)]),
  ('snare2 (14") at 10 / 14 / 18 in',[hit('SNRE_722_SPsnare2_DRY7S',1.3,size_in=s_) for s_ in (10,14,18)])])
# octoban tube length: sweep + melody
mel=[]
m=M('TOM_736_SPoctoban1_DRY7S'); notes=[1.0,0.89,0.79,0.75,0.67,0.75,0.84,1.0,1.19,1.0]
out=[]
for i,L_ in enumerate(notes):
    m.set('tube_len',L_); m.strike(0.75+0.15*(i%2==0)); out.append(m.render(int(0.22*SR)))
out.append(m.render(int(1.0*SR))); melody=np.concatenate(out)
write('10_octoban_tube_length',[
  ('octoban1: tube length x 0.7 / 0.85 / 1.0 / 1.2 / 1.4',[hit('TOM_736_SPoctoban1_DRY7S',1.0,tube_len=L_) for L_ in (0.7,0.85,1.0,1.2,1.4)]),
  ('octoban4: tube length x 0.7 / 1.0 / 1.4',[hit('TOM_739_SPoctoban4_DRY7S',1.0,tube_len=L_) for L_ in (0.7,1.0,1.4)]),
  ('one octoban played melodically by changing tube length per hit',[melody])])
