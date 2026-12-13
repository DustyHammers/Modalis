import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
def ulaw(u, invert):
    u=u.astype(np.int64)
    if invert: u=(~u)&0xff
    s=(u>>7)&1; e=(u>>4)&7; m=u&15
    mag=(((m<<3)+0x84)<<e)-0x84
    return np.where(s==1,-mag,mag).astype(float)
def alaw(a):
    a=(a.astype(np.int64)^0x55)&0xff
    s=a&0x80; e=(a>>4)&7; m=a&15
    mag=np.where(e==0,(m<<4)+8,((m<<4)+0x108)<<(e-1))
    return np.where(s,mag,-mag).astype(float)
def sm(v): return np.std(np.diff(v))/(np.std(v)+1e-9)
for k in (1,3,6,20):
    u=np.frombuffer(BB[k][:928],dtype=np.uint8)
    print(k+1,'int8 %.3f'%sm(u.view(np.int8).astype(float)),'ulaw %.3f'%sm(ulaw(u,True)),'ulaw-noinv %.3f'%sm(ulaw(u,False)),'alaw %.3f'%sm(alaw(u)),
          'signmag %.3f'%sm(np.where(u&0x80,-(u&0x7f),u&0x7f).astype(float)))
