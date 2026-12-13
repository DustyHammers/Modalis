import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
for k in list(range(2,20))+[40,60,80,100]:
    s=np.frombuffer(BB[k][928:1016],dtype='>i2').astype(float); a=np.frombuffer(BB[k][:928],dtype=np.int8).astype(float)
    for lag in (0,1,2):
        X=np.c_[s[1:44-0], s[0:43], np.ones(43)]
        y=a[1+lag:44+lag]
        coef,res,_,_=np.linalg.lstsq(X,y,rcond=None)
        r=1-np.sum((X@coef-y)**2)/np.sum((y-y.mean())**2)
        if lag==0: out=[]
        out.append('lag%d g0=%7.3f g1=%7.3f c=%6.1f R2=%.3f'%(lag,*coef,r))
    print(k+1,' | '.join(out))
