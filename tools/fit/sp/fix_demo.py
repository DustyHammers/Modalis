import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
from modal import onset
gap=np.zeros(int(0.3*SR)); big=np.zeros(int(0.8*SR)); seq=[]; lines=[]; t=0
def eng(path,v,dur,**k):
    m=ModalDrum(path,vel_range_db=0,**k); m.strike(1-(v-1)/6); y=m.render(int(dur*SR)); f=int(.15*SR); y[-f:]*=np.linspace(1,0,f); return y
def add(label,clips):
    global t
    lines.append(f'{t:7.2f}s  {label}')
    for c in clips:
        seq.extend([c,gap]); t+=(len(c)+len(gap))/SR
    seq.append(big); t+=len(big)/SR
for d,vs,dur in (('TOM_735_SPgongtom1_DRY7S',(1,4,7),4.5),('TOM_732_SPtom4_DRY7S',(2,),3.5),('TOM_733_SPtom5_DRY7S',(2,),3.5),('TOM_734_SPtom6_DRY7S',(2,),3.5),('TOM_737_SPoctoban2_DRY7S',(2,),1.2)):
    for v in vs:
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]; ref=np.sqrt(np.mean(x[:int(.3*SR)]**2))
        lv=lambda y: y*ref/np.sqrt(np.mean(y[:int(.3*SR)]**2))
        add(f'{d} v{v}: ORIGINAL -> previous model -> fixed model',[x,lv(eng(f'models_v1_backup/{d}.json',v,dur)),lv(eng(f'models/{d}.json',v,dur))])
add('TOM_735_SPgongtom1_DRY7S fixed model, strike position 0 / 0.35 / 0.6 / 0.85',[0.5*eng('models/TOM_735_SPgongtom1_DRY7S.json',2,4.5,strike_pos=r) for r in (0,0.35,0.6,0.85)])
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/11_fundamental_decay_fix.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/11_fundamental_decay_fix.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s')
