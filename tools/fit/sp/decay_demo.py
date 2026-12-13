import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
from modal import onset
# Uses engine.py unchanged; only scales the per-mode decay rates after each strike.
class Ring(ModalDrum):
    def __init__(s,path,ring=1.0,tilt=True,**k):
        super().__init__(path,**k); s.ring=ring; s.tilt=tilt; s.f0=min(s.LF[-1][np.argmax(s.A[-1]**2/np.maximum(s.LD[-1],.5))],400)
    def strike(s,vel):
        super().strike(vel)
        if s.tilt:   # low modes get the full extension, highs less (keeps the drum from turning metallic)
            w=np.clip(1-0.35*np.log2(np.maximum(s.F,1)/(2*s.f0)),0.3,1.0)
        else: w=np.ones_like(s.F)
        s.D=s.D/(s.ring**w)
drums=['TOM_729_SPtom1_DRY7S','TOM_730_SPtom2_DRY7S','TOM_731_SPtom3_DRY7S','TOM_732_SPtom4_DRY7S','TOM_733_SPtom5_DRY7S','TOM_734_SPtom6_DRY7S',
       'TOM_735_SPgongtom1_DRY7S','TOM_736_SPoctoban1_DRY7S','TOM_737_SPoctoban2_DRY7S','TOM_738_SPoctoban3_DRY7S','TOM_739_SPoctoban4_DRY7S']
V=2; gap=np.zeros(int(0.3*SR)); big=np.zeros(int(0.8*SR)); seq=[]; lines=['Each drum (layer v2): ORIGINAL -> engine as analysed (x1) -> ring x2 -> ring x4  (low modes get the full extension, highs less)','']
def lvl(y,ref): return y*ref/np.sqrt(np.mean(y[:int(.3*SR)]**2)+1e-12)
def tail(y,n=int(0.3*SR)):
    y=y.copy(); y[-n:]*=np.linspace(1,0,n); return y
t=0.0
for d in drums:
    x,_=sf.read(f'wav/{d}_v{V}.wav'); x=x[onset(x):]; ref=np.sqrt(np.mean(x[:int(.3*SR)]**2))
    clips=[x]
    for r,dur in ((1,2.5),(2,5.0),(4,9.0)):
        m=Ring(f'models/{d}.json',ring=r,vel_range_db=0); m.strike(1-(V-1)/6); clips.append(tail(lvl(m.render(int(dur*SR)),ref)))
    lines.append(f'{t:7.2f}s  {d}')
    for c in clips: seq+=[c,gap]; t+=(len(c)+len(gap))/SR
    seq.append(big); t+=len(big)/SR
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/05_longer_decay_toms_octobans_gong.wav',y.astype(np.float32),SR,subtype='PCM_24')
# uniform vs tilted comparison on two drums
seq=[]; lines2=['ring x4: UNIFORM (every mode x4) then TILTED (lows x4, highs less)','']; t=0
for d in ('TOM_732_SPtom4_DRY7S','TOM_737_SPoctoban2_DRY7S','TOM_735_SPgongtom1_DRY7S'):
    x,_=sf.read(f'wav/{d}_v{V}.wav'); x=x[onset(x):]; ref=np.sqrt(np.mean(x[:int(.3*SR)]**2))
    lines2.append(f'{t:7.2f}s  {d}')
    for tl in (False,True):
        m=Ring(f'models/{d}.json',ring=4,tilt=tl,vel_range_db=0); m.strike(1-(V-1)/6); c=tail(lvl(m.render(int(8*SR)),ref)); seq+=[c,gap]; t+=(len(c)+len(gap))/SR
    seq.append(big); t+=len(big)/SR
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/06_ring_x4_uniform_vs_tilted.wav',y.astype(np.float32),SR,subtype='PCM_24')
open('out/05_longer_decay_order.txt','w').write('\n'.join(lines)); open('out/06_ring_order.txt','w').write('\n'.join(lines2))
print('\n'.join(lines)); print('\n'.join(lines2))
