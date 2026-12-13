import sys, numpy as np, json; sys.path.insert(0,'.')
from engine import ModalDrum, SR
D=['TOM_736_SPoctoban1_DRY7S','TOM_737_SPoctoban2_DRY7S','TOM_738_SPoctoban3_DRY7S','TOM_739_SPoctoban4_DRY7S']
out=[]
for d in D:
    pk=[];bp=[]
    for v in np.linspace(0.02,1,40):
        m=ModalDrum(f'models/{d}.json',vel_range_db=0); m.strike(float(v)); y=m.render(int(0.3*SR))
        p=20*np.log10(np.abs(y[:int(.02*SR)]).max()); pk.append(p); bp.append(10*np.log10(np.mean(y[int(.05*SR):int(.3*SR)]**2))-p)
    cl=max(max(map(abs,l['click'])) for l in json.load(open(f'models/{d}.json'))['layers'])
    out.append('%s pk %.1f..%.1f step %.1f body/pk %.1f..%.1f clickmax %.2f'%(d[4:15],min(pk),max(pk),np.abs(np.diff(pk)).max(),min(bp),max(bp),cl))
print(' | '.join(out))
