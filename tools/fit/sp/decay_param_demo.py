import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, sequence, SR
drums=[l.strip() for l in open('drums.txt')]
drums=sorted(drums,key=lambda d:(['KICK','SNRE','TOM'].index(d.split('_')[0]),d))
SET=(0.5,1.0,2.5)
def ring(y):
    e=np.sqrt(np.convolve(y**2,np.ones(2205)/2205,'same')); db=20*np.log10(e/e.max()+1e-12)
    return np.argmax(db<-60)
gap=np.zeros(int(0.25*SR)); big=np.zeros(int(0.7*SR)); seq=[]; lines=[f'Each drum, one hit (vel 0.83) at Decay = {SET[0]} / {SET[1]} / {SET[2]}  (1 = as sampled; range 0.25-4)','']; t=0
for d in drums:
    lines.append(f'{t:7.2f}s  {d}')
    for dc in SET:
        m=ModalDrum(f'models/{d}.json',decay=dc,vel_range_db=0); m.strike(0.83); y=m.render(int(8*SR))
        n=min(len(y),int(ring(y)*1.05)+int(0.15*SR)); y=y[:n]; y[-int(.1*SR):]*=np.linspace(1,0,int(.1*SR))
        seq+=[y*0.5,gap]; t+=(n+len(gap))/SR
    seq.append(big); t+=len(big)/SR
# live automation: decay changed while the drums ring
lines+=['',f'{t:7.2f}s  LIVE: floor tom (tom5) hit, Decay swept 1 -> 4 over 2 s, then dropped to 0.25 (choke-like)']
m=ModalDrum('models/TOM_733_SPtom5_DRY7S.json',vel_range_db=0); m.strike(0.85); out=[]
for k in range(int(4.0*SR/512)):
    tt=k*512/SR; m.set_decay(1+3*min(tt/2,1) if tt<3.0 else 0.25); out.append(m.render(512))
y=np.concatenate(out); seq+=[y*0.5,big]; t+=(len(y)+len(big))/SR
lines.append(f'{t:7.2f}s  LIVE: octoban roll with Decay rising from 0.4 to 3 across the roll')
m=ModalDrum('models/TOM_737_SPoctoban2_DRY7S.json',vel_range_db=12); out=[]
for k in range(int(4.5*SR/512)):
    tt=k*512/SR
    if tt<3.0 and (k%5==0): m.strike(0.55+0.3*(k%10==0))
    m.set_decay(0.4+2.6*min(tt/3,1)); out.append(m.render(512))
y=np.concatenate(out); seq+=[y*0.5]
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/07_decay_parameter_all_drums.wav',y.astype(np.float32),SR,subtype='PCM_16')
open('out/07_decay_parameter_order.txt','w').write('\n'.join(lines)); print('\n'.join(lines)); print(len(y)/SR,'s')
