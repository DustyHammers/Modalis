"""Round 4 renders: B2 stereo (one stereo pattern per mode) for 10/12/16, and glide speed variants (mono, the glide's
time constants x1.0 / x0.6 / x0.4, depth unchanged) for 10/12/13/14. Same strikes and gain as round 2."""
import sys, os, json, numpy as np, soundfile as sf, subprocess
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
out=sys.argv[1]; G=float(sys.argv[2]); vels=np.linspace(0.125,1.0,8)
N={'TOM_970_Tom10in':'Tom10in','TOM_971_Tom12in':'Tom12in','TOM_972_Tom13in':'Tom13in','TOM_973_Tom14in':'Tom14in','TOM_975_Floor16in':'Floor16in'}
def ladder(engs,gap):
    ys=[[] for _ in engs]
    for v in vels:
        for e,y in zip(engs,ys): e.strike(float(v)); y.append(e.render(int(gap*SR)))
    for e,y in zip(engs,ys): y.append(e.render(int(2.5*SR)))
    return [np.concatenate(y) for y in ys]
def write(n,tag,y):
    w=f'{out}/{n}_head_ladder_{tag}.wav'; sf.write(w,y*G,SR,subtype='PCM_16')
    subprocess.run(['ffmpeg','-y','-loglevel','error','-i',w,'-b:a','320k',w[:-4]+'.mp3'],check=True); print(n,tag,'peak %.2f'%(np.abs(y).max()*G),flush=True)
for d in ('TOM_970_Tom10in','TOM_971_Tom12in','TOM_975_Floor16in'):
    gap=3.5 if 'Floor' in d else 2.5
    eL=ModalDrum(f'models_L2/{d}.json'); eR=ModalDrum(f'models_R2/{d}.json'); eR.rng=np.random.default_rng(8); eR.brng=np.random.default_rng(12)
    l,r=ladder([eL,eR],gap); write(N[d],'B2_stereo_fixed_image',np.c_[l,r])
os.makedirs('/tmp/gv',exist_ok=True)
for d in ('TOM_970_Tom10in','TOM_971_Tom12in','TOM_972_Tom13in','TOM_973_Tom14in'):
    for s in (1.0,0.6,0.4):
        m=json.load(open(f'models/{d}.json'))
        for l in m['layers']: l['glide_tau']*=s; l['glide_tau2']=l.get('glide_tau2',1.0)*s
        p=f'/tmp/gv/{d}.json'; json.dump(m,open(p,'w'))
        y,=ladder([ModalDrum(p)],2.5); write(N[d],'glide_speed_x%.1f'%s,y)
