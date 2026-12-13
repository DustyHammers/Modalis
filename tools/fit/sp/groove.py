import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, sequence, SR
from modal import onset
kit={'k':'KICK_707_SPkick2_DRY7S','s':'SNRE_722_SPsnare2_DRY7S','t1':'TOM_729_SPtom1_DRY7S','t2':'TOM_731_SPtom3_DRY7S','t3':'TOM_733_SPtom5_DRY7S'}
bpm=96; s16=60/bpm/4; rng=np.random.default_rng(3)
ev=[]
def hit(step,dr,v): ev.append((0.05+step*s16+rng.normal(0,0.004)*(step>0),dr,float(np.clip(v+rng.normal(0,0.04),0.05,1))))
for bar in range(3):
    b=bar*16
    for st in (0,7,10): hit(b+st,'k',0.85 if st==0 else 0.7)
    for st in (4,12): hit(b+st,'s',0.9)
    for st in (2,6,9,14): hit(b+st,'s',0.22)   # ghost notes
# fill bar
b=48
for i,(dr,v) in enumerate([('s',.8),('s',.5),('t1',.8),('t1',.6),('t1',.9),('t2',.7),('t2',.85),('t2',.6),('t3',.9),('t3',.7),('t3',.95),('t3',.8),('s',.6),('t2',.9),('k',.9),('t3',1.0)]):
    hit(b+i,dr,v)
hit(64,'k',1.0); hit(64,'t3',0.6)
dur=0.05+65*s16+2.5
# modal kit
drums={k:ModalDrum(f'models/{v}.json',vel_range_db=26) for k,v in kit.items()}
pan={'k':0,'s':-0.1,'t1':-0.45,'t2':0.05,'t3':0.45}
def render_stereo(render_one):
    L=np.zeros(int(dur*SR)); R=np.zeros(int(dur*SR))
    for dr in kit:
        y=render_one(dr); g=np.sqrt(0.5); p=pan[dr]
        L+=y*np.cos((p+1)*np.pi/4)*1.41*g; R+=y*np.sin((p+1)*np.pi/4)*1.41*g
    return np.c_[L,R]
mod=render_stereo(lambda dr: sequence({dr:drums[dr]},[e for e in ev if e[1]==dr],dur))
# original samples: velocity -> nearest of the 7 layers, same 26 dB velocity gain law
layers={dr:[sf.read(f'wav/{n}_v{v}.wav')[0] for v in range(1,8)] for dr,n in kit.items()}
for dr in layers: layers[dr]=[x[onset(x):] for x in layers[dr]]
def samp(dr):
    y=np.zeros(int(dur*SR))
    for t,d,v in ev:
        if d!=dr: continue
        li=int(round((1-v)*6)); x=layers[dr][li]*10**(-26*(1-v)**1.3/20)
        i=int(t*SR); n=min(len(x),len(y)-i); y[i:i+n]+=x[:n]
    return y
org=render_stereo(samp)
# level match the two renders
mod*=np.sqrt(np.mean(org**2)/np.mean(mod**2))
pk=max(np.abs(mod).max(),np.abs(org).max())
gap=np.zeros((int(0.8*SR),2))
sf.write('out/04_groove_original_samples_then_modal_engine.wav',(np.r_[org,gap,mod]*0.89/pk).astype(np.float32),SR,subtype='PCM_24')
print('groove len',round(dur,2),'s each; events',len(ev))
