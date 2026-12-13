import sys, glob, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
rows=[]
for f in sys.argv[1:]:
    pay=[e[2][6:-1] for e in events(f) if e[0]=='sysex']
    for p in pay[1:]:
        b=block_bytes(p)[:1020]
        s=np.frombuffer(b[928:1016],dtype='>i2').astype(float); a=np.frombuffer(b[:928],dtype=np.int8).astype(float)
        m0,m1=np.frombuffer(b[1016:1020],dtype='>u2')
        X=np.c_[s[1:44], s[0:43]]; y=a[1:44]
        if np.abs(s).max()<300: continue
        coef,*_=np.linalg.lstsq(X,y,rcond=None)
        r=1-np.sum((X@coef-y)**2)/np.sum((y-y.mean())**2+1e-9)
        if r<0.995: continue
        g=coef[0]; lam=-coef[1]/coef[0]
        rows.append((m0>>8,m0&255,m1>>8,m1&255,g,lam))
R=np.array(rows)
print(len(R))
# lambda vs hi
for h in np.unique(R[:,0]):
    sel=R[R[:,0]==h]; print('hi=%2d n=%4d lam mean=%.4f sd=%.4f'%(h,len(sel),sel[:,5].mean(),sel[:,5].std()))
# gain vs lo
for lo in np.unique(R[:,1])[::3]:
    sel=R[R[:,1]==lo]; print('lo=%3d n=%3d log2g mean=%.3f sd=%.3f'%(lo,len(sel),np.log2(sel[:,4]).mean(),np.log2(sel[:,4]).std()))
print('--- lambda vs m1hi/128')
d=R[:,5]-R[:,2]/128; print('mean diff %.5f sd %.5f'%(d.mean(),d.std()))
lg=np.log2(R[:,4])-(R[:,1]-48)/6; print('gain resid mean %.4f sd %.4f'%(lg.mean(),lg.std()))
print('m1 low byte values',np.unique(R[:,3]))
