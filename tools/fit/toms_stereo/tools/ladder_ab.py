"""A/B ladders for the stereo experiment: same strikes, same gain (round 2's), 8 hits soft to hard.
A: mono (models/), B: stereo (models_L + models_R, the R noise layer decorrelated), C: mono, beating tuned (models_M)."""
import sys, numpy as np, soundfile as sf, subprocess
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
names={'TOM_970_Tom10in':'Tom10in','TOM_971_Tom12in':'Tom12in','TOM_975_Floor16in':'Floor16in'}
out=sys.argv[1]; G=float(sys.argv[2]); vels=np.linspace(0.125,1.0,8)
def ladder(engs,gap):
    ys=[[] for _ in engs]
    for v in vels:
        for e,y in zip(engs,ys): e.strike(float(v)); y.append(e.render(int(gap*SR)))
    for e,y in zip(engs,ys): y.append(e.render(int(2.5*SR)))
    return [np.concatenate(y) for y in ys]
for d,n in names.items():
    gap=3.5 if 'Floor' in d else 2.5
    a,=ladder([ModalDrum(f'models/{d}.json')],gap)
    eL=ModalDrum(f'models_L/{d}.json'); eR=ModalDrum(f'models_R/{d}.json'); eR.rng=np.random.default_rng(8); eR.brng=np.random.default_rng(12)
    bl,br=ladder([eL,eR],gap)
    c,=ladder([ModalDrum(f'models_M/{d}.json')],gap)
    for tag,y in (('A_mono',a),('B_stereo',np.c_[bl,br]),('C_mono_tuned',c)):
        w=f'{out}/{n}_head_ladder_{tag}.wav'; sf.write(w,y*G,SR,subtype='PCM_16')
        subprocess.run(['ffmpeg','-y','-loglevel','error','-i',w,'-b:a','320k',w[:-4]+'.mp3'],check=True)
        print(n,tag,'peak %.2f'%(np.abs(y).max()*G),flush=True)
