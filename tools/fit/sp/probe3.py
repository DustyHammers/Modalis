import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
ev=[e for e in events(sys.argv[1]) if e[0]=='sysex']
pay=[e[2][6:-1] for e in ev]
def bits7(b):
    a=np.frombuffer(bytes(b),dtype=np.uint8)
    return np.unpackbits(a[:,None],axis=1)[:,1:].ravel()
def w16(bits,off,n=16):
    b=bits[off:]; m=len(b)//n; w=b[:m*n].reshape(m,n)
    v=(w.astype(np.int64)*(1<<np.arange(n-1,-1,-1))).sum(1)
    return np.where(v>=1<<(n-1),v-(1<<n),v)
for bi in (2,5,10,30,100,200):
    bits=bits7(pay[bi]); res=[]
    for off in range(16):
        v=w16(bits,off).astype(float)
        res.append(round(np.std(np.diff(v))/(np.std(v)+1e-9),3))
    print(bi,res)
