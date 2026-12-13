import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
for k in range(0,12):
    b=np.frombuffer(BB[k][:928],dtype=np.int8).astype(float)
    w=np.frombuffer(BB[k][928:1020],dtype='>i2').astype(float)
    wn=np.frombuffer(BB[k+1][928:1020],dtype='>i2').astype(float)
    bn=np.frombuffer(BB[k+1][:928],dtype=np.int8).astype(float)
    meta=w[-2:]
    print(k+1,'sum8=%6d'%b.sum(),'snipEnd=%6d'%w[-3],'nextSnip0=%6d'%wn[0],
          'last8=%4d first8next=%4d'%(b[-1],bn[0]),'b[:4]',b[:4],'meta',int(meta[0]),hex(int(meta[1])&0xffff),
          'max|b|',int(np.abs(b).max()))
