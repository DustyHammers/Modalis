import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
for k in (12,13,14,40,80):
    s=np.frombuffer(BB[k][928:1016],dtype='>i2').astype(float); a=np.frombuffer(BB[k][:928],dtype=np.int8).astype(float)
    print(k+1,'a[:44]',list(a[:44].astype(int)))
    print('   corr first44 %.3f  last44 %.3f'%(np.corrcoef(a[:44],s)[0,1],np.corrcoef(a[-44:],s)[0,1]))
