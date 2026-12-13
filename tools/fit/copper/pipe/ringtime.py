import sys, json, numpy as np
sys.path.insert(0,'/home/claude/work/kit79/prototype'); sys.path.insert(0,'tools')
from engine import ModalDrum, SR
from scipy.signal import butter, sosfiltfilt
OCT=[250,500,1000,2000,4000]
def ring(path, art, v):
    e=ModalDrum(path,vel_range_db=0,variation=False); e.strike(v,art=art); y=e.render(int(4*SR))
    def t40(z):
        env=np.sqrt(np.convolve(z**2,np.ones(441)/441,'same')); db=20*np.log10(env/env.max()+1e-12); pk=np.argmax(db)
        below=np.where(db[pk:]<-40)[0]; return (below[0] if len(below) else len(db)-pk)/SR
    out=[t40(y)]
    for f in OCT: out.append(t40(sosfiltfilt(butter(3,[f/1.414,f*1.414],'band',fs=SR,output='sos'),y)))
    return out
if __name__=='__main__':
    for p,arts in (('/home/claude/work/kit79/resources/models/SNRE_720_SPsnare1_shared.json',('head','rim','side')),('/home/claude/work/kit79/resources/models/SNRE_722_SPsnare2_shared.json',('head','rim','side')),
                   ('models/SNRE_CU1_copperL_on_shared.json',('head','rim','side')),('models/SNRE_CU2_copperL_off_shared.json',('head','rim','side')),('models/SNRE_CU3_copperH_on_shared.json',('head','rim','side'))):
        for a in arts:
            for v in (1.0,0.5):
                r=ring(p,a,v); print(f"{p.split('/')[-1][:22]:22s} {a:4s} v{v}: to -40 dB {r[0]:.2f}s | "+' '.join(f'{f}:{x:.2f}' for f,x in zip(OCT,r[1:])))
