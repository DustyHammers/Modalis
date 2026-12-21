import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
import evalb as E
d,v=sys.argv[1],int(sys.argv[2])
m=json.load(open(f'models/{d}.json')); l=m['layers'][v-1]; nl=len(m['layers'])
x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
e=ModalDrum(f'models/{d}.json',vel_range_db=0,variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
Lx=E.levels(x); Ly=E.levels(y); strong=np.argsort(-Lx[:,1])[:10]
F=np.array(l['freq']);A=np.array(l['amp']);D=np.array(l['decay'])
for b in sorted(strong):
    lo,hi=E.BANDS[b]; k=np.where((F>=lo)&(F<hi)&(A>0))[0]
    print('%6.0f rec %s | mdl %s | %s'%(np.sqrt(lo*hi),' '.join('%6.1f'%q for q in Lx[b,:5]),' '.join('%6.1f'%q for q in Ly[b,:5]),' '.join('%.0f/%.1f/%.3f'%(F[q],D[q],A[q]) for q in k[np.argsort(-A[k])][:4])))
