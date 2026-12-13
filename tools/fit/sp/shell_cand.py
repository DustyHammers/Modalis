import sys,json,numpy as np; sys.path.insert(0,'/home/claude/work')
from shell_glide3 import analyse
c=343.0
DIM={'TOM_729':(10,8),'TOM_730':(12,9),'TOM_731':(13,10),'TOM_732':(14,11),'TOM_733':(16,16),'TOM_734':(18,16)}   # depths assumed (typical), not from the catalog
def cav(Din,Lin):
    D=Din*0.0254; L=Lin*0.0254
    return {'axial':c/(2*L),'trans(1,0)':1.841*c/(np.pi*D),'trans(2,0)':3.054*c/(np.pi*D),'axial2':c/L}
for name in sys.argv[1:]:
    res={}
    for lay in (1,2):
        g,r=analyse(name,lay)
        for f,w,a,k in r: res.setdefault(k,[]).append((f,w,a))
    rows=[(np.mean([q[0] for q in v]),max(q[1] for q in v),max(q[2] for q in v),k) for k,v in res.items() if len(v)==2]
    rows.sort(); amax=max(r[2] for r in rows)
    glid=[r for r in rows if r[1]>0.6 and r[2]>0.15*amax]
    fixed=[r for r in rows if r[1]<0.3 and r[2]>0.05*amax and not any(abs(r[0]/q[0]-1)<0.06 for q in glid)]
    key=name[:7]; cv=cav(*DIM[key]) if key in DIM else {}
    print(name,'| assumed size %s"'%('x'.join(map(str,DIM.get(key,('?','?'))))),'| air-cavity predictions:',' '.join('%s %.0f'%(k,v) for k,v in cv.items()))
    print('   steady in both hardest layers (not a split twin of a gliding partial):',' '.join('%.0f (%.0f%% of strongest)'%(f,100*a/amax) for f,w,a,k in fixed))
