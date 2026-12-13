import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
for k in range(0,14):
    b=np.frombuffer(BB[k][:928],dtype=np.int8).astype(float)
    w=np.frombuffer(BB[k][928:1016],dtype='>i2').astype(float)
    m=np.frombuffer(BB[k][1016:1020],dtype='>u2')
    wn=np.frombuffer(BB[k+1][928:1016],dtype='>i2').astype(float)
    d=np.diff(w); bb=b[1:44]
    a=(d@bb)/(bb@bb)
    rec=w[0]+np.concatenate([[0],np.cumsum(a*b[1:])])
    err44=np.abs(rec[:44]-w).max()
    print(k+1,'scale=%7.2f'%a,'log2=%5.2f'%np.log2(abs(a)), 'recEnd=%7.0f nextStart=%7.0f'%(rec[-1]+a*0,wn[0]),'err44=%5.0f'%err44,'meta',m, hex(m[0]),hex(m[1]))
