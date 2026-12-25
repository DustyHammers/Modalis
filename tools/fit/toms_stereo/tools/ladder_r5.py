"""Round 5: all seven toms with the modelled stick attack, three versions: mono (models/), mono with the beating set to
the stereo listen (models_M/), stereo with one image per mode (models_L2 + models_R2). 8 hits soft to hard, plugin
defaults, one common gain for every file (peak -1 dBFS over all)."""
import sys, numpy as np, soundfile as sf, subprocess
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
out=sys.argv[1]; vels=np.linspace(0.125,1.0,8)
N={'TOM_970_Tom10in':'Tom10in','TOM_971_Tom12in':'Tom12in','TOM_972_Tom13in':'Tom13in','TOM_973_Tom14in':'Tom14in','TOM_974_Tom15in':'Tom15in','TOM_975_Floor16in':'Floor16in','TOM_976_Floor18in':'Floor18in'}
def ladder(engs,gap):
    ys=[[] for _ in engs]
    for v in vels:
        for e,y in zip(engs,ys): e.strike(float(v)); y.append(e.render(int(gap*SR)))
    for e,y in zip(engs,ys): y.append(e.render(int(2.5*SR)))
    return [np.concatenate(y) for y in ys]
R={}
for d,n in N.items():
    gap=3.5 if ('Floor' in d or '15' in d) else 2.5
    R[(n,'mono')]=ladder([ModalDrum(f'models/{d}.json')],gap)[0]
    R[(n,'mono_tuned')]=ladder([ModalDrum(f'models_M/{d}.json')],gap)[0]
    eL=ModalDrum(f'models_L2/{d}.json'); eR=ModalDrum(f'models_R2/{d}.json'); eR.rng=np.random.default_rng(8); eR.brng=np.random.default_rng(12)
    l,r=ladder([eL,eR],gap); R[(n,'stereo_fixed')]=np.c_[l,r]; print(n,'rendered',flush=True)
G=10**(-1/20)/max(np.abs(y).max() for y in R.values()); print('gain %.3f'%G)
for (n,tag),y in R.items():
    w=f'{out}/{n}_head_ladder_{tag}.wav'; sf.write(w,y*G,SR,subtype='PCM_16')
    subprocess.run(['ffmpeg','-y','-loglevel','error','-i',w,'-b:a','320k',w[:-4]+'.mp3'],check=True)
