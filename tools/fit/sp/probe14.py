import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
A=[np.frombuffer(b[:928],dtype=np.int8).astype(float) for b in BB]
S=[np.frombuffer(b[928:1016],dtype='>i2').astype(float) for b in BB]
M=[np.frombuffer(b[1016:1020],dtype='>u2') for b in BB]
for k in range(8,22):
    a,s,an=A[k],S[k],A[k+1]
    # order A: a then s
    gA_end = (2*s[0]-s[1])/(2*a[-1]-a[-2]+1e-9)   # predict a[928]
    gA_start=(2*s[-1]-s[-2])/(2*an[0]-an[1]+1e-9) if True else 0
    # order B: s then a  -> s[-1] next to a[0]; prev block a[-1] next to s[0]
    gB = (2*s[-1]-s[-2])/(2*a[0]-a[1]+1e-9)
    print(k+1,'A: g_end=%8.1f g_next_start=%8.1f | B: g=%8.1f | meta %5d %04x  hi=%d lo=%d'%(gA_end,gA_start,gB,M[k][0],M[k][1],M[k][0]>>8,M[k][0]&255))
