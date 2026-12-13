import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
B=np.concatenate([np.frombuffer(b[:928],dtype=np.int8).astype(float) for b in BB])
for k in range(1,6):
    w=np.frombuffer(BB[k][928:1016],dtype='>i2').astype(float)
    best=[]
    for off in range(0,len(B)-44):
        seg=B[off:off+44]
        c=np.corrcoef(seg,w)[0,1] if seg.std()>0 else 0
        best.append(c)
    best=np.array(best); i=np.argsort(best)[-3:][::-1]
    print('blk',k+1,'snippet best match at 8bit idx',i,'(block-rel',[(j//928, j%928) for j in i],') corr',best[i].round(3), 'scale',[ (w.std()/B[j:j+44].std()).round(1) for j in i])
