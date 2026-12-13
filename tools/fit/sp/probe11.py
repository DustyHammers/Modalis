import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
for k in range(0,10):
    b=np.frombuffer(BB[k][:928],dtype=np.int8).astype(float)
    w=np.frombuffer(BB[k][928:1016],dtype='>i2').astype(float)
    res=[]
    for name,ref in (('x',w),('dx',np.diff(w))):
        for lag in range(-3,6):
            n=len(ref)
            if lag<0: r=ref[-lag:]; bb=b[:n+lag]
            else: r=ref; bb=b[lag:lag+n]
            c=np.corrcoef(r,bb)[0,1]; res.append((round(c,3),name,lag))
    res.sort(reverse=True); print(k+1,res[:3])
