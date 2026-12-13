import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, sequence, SR
from modal import onset
M=lambda d,**k: ModalDrum(f'models/{d}.json',**k)
KICK='KICK_707_SPkick2_DRY7S'; SN='SNRE_722_SPsnare2_DRY7S'; T1='TOM_729_SPtom1_DRY7S'; T3='TOM_731_SPtom3_DRY7S'; T5='TOM_733_SPtom5_DRY7S'; T4='TOM_732_SPtom4_DRY7S'
def norm(y,pk=0.89): return y*pk/np.max(np.abs(y))
sec=[]; marks=[]
def add(y,label): marks.append((sum(len(s) for s in sec)/SR,label)); sec.append(y); sec.append(np.zeros(int(0.5*SR)))
# 1. continuous velocity sweep (layers are interpolated, no switching)
d={'t':M(T4)}; ev=[(0.05+i*0.42,'t',v) for i,v in enumerate(np.linspace(0.12,1.0,12))]
add(sequence(d,ev,5.6),'Velocity sweep, tom4: 12 hits soft->hard (continuous layer morph + glide grows with velocity)')
# 2. rolls: re-strikes accumulate in the same bank
d={'s':M(SN)}; ev=[]; t=0.05
for i in range(40): ev.append((t,'s',0.25+0.7*i/39)); t+=0.045
add(sequence(d,ev,t+0.9),'Snare roll crescendo (one resonator bank, strikes superpose)')
d={'t':M(T5)}; ev=[]; t=0.05
for i in range(24): ev.append((t,'t',0.55+0.4*(i%2==0))); t+=0.06
add(sequence(d,ev,t+1.6),'Floor-tom roll: tension-modulation glide accumulates, pitch bends up while rolling')
# 3. what samples cannot do: tune / decay / glide
for ts in (-7,-3.5,0,3.5,7):
    d={'t':M(T3,tune_semi=ts)}; add(sequence(d,[(0.03,'t',0.9)],1.3),f'tom3 tune {ts:+} st')
for ds in (2.5,1.0,0.35):
    d={'t':M(T4,decay=1/ds)}; add(sequence(d,[(0.03,'t',0.9)],2.0),f'tom4 damping x{ds}')
for ga in (0.0,1.0,2.5):
    d={'k':M(KICK,glide_amt=ga)}; add(sequence(d,[(0.03,'k',1.0)],0.9),f'kick glide x{ga}')
for cm in (1.0,0.0):
    d={'s':M(SN,click_mix=cm)}; add(sequence(d,[(0.03,'s',1.0)],0.8),f'snare contact click {"on" if cm else "off (fully parametric)"}')
y=np.concatenate(sec); sf.write('out/03_engine_features_demo.wav',norm(y).astype(np.float32),SR,subtype='PCM_24')
open('out/03_engine_features_demo_timeline.txt','w').write('\n'.join(f'{t:6.2f}s  {l}' for t,l in marks))
print('\n'.join(f'{t:6.2f}s  {l}' for t,l in marks))
