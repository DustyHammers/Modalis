import sys,json,numpy as np
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
from glidecmp import ripple
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); l=m['layers'][3]; F=np.array(l['freq']);A=np.array(l['amp']);D=np.maximum(np.array(l['decay']),.3); fm=F[np.argmax(np.where(F<600,A**2/D,0))]
    out=[]
    for k in range(13):
        v=1-k/12; e=ModalDrum(f'models/{d}.json',variation=False,vel_range_db=0); e.strike(v); y=e.render(int(3*SR)); y=y[onset(y):]
        out.append('%s%.1f'%('L' if k%2==0 else 'm',ripple(y,fm)))
    print(d[4:],' '.join(out),flush=True)
