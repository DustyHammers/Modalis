import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
import evalb as E
d,v=sys.argv[1],int(sys.argv[2]); bands=[float(q) for q in sys.argv[3:]]
m=json.load(open(f'models/{d}.json')); nl=len(m['layers']); l=m['layers'][v-1]
x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
def rend(**kw):
    e=ModalDrum(f'models/{d}.json',vel_range_db=0,variation=False,**kw); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); return y
full=rend(); o=onset(full)
parts={'full':full,'modes only':rend(noise_mix=0,use_click=False),'no click':rend(use_click=False),'no noise':rend(noise_mix=0)}
Lx=E.levels(x)
for b in bands:
    k=int(np.argmin([abs(np.sqrt(lo*hi)-b) for lo,hi in E.BANDS]))
    print('%5.0f rec   %s'%(b,' '.join('%6.1f'%q for q in Lx[k,:4])))
    for n,y in parts.items(): print('      %-10s %s'%(n,' '.join('%6.1f'%q for q in E.levels(y[o:][:len(x)])[k,:4])))
nb=l.get('noise_bands'); print('noise bands:',[ (round(q['fc'] if isinstance(q,dict) and 'fc' in q else 0),) for q in (nb or [])][:3], type(nb), (list(nb[0].keys()) if nb and isinstance(nb[0],dict) else nb[:2] if nb else None))
print('click keys', [k for k in l if 'click' in k or 'trans' in k])
