import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
for k in (12,13,14,40,80):
    s=np.frombuffer(BB[k][928:1016],dtype='>i2'); a=np.frombuffer(BB[k][:928],dtype=np.int8)
    print(k+1,list(s)); 
    # try: does s match a decimated by 21?
    for st in (21,):
        d=a[::st][:44].astype(float)
        print('   corr with a[::21]: %.3f'%np.corrcoef(d,s)[0,1], ' a[::21]=',list(a[::21][:44]))
