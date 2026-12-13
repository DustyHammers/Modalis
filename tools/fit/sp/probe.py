import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
ev=[e for e in events(sys.argv[1]) if e[0]=='sysex']
pay=[e[2][6:-1] for e in ev]
print(len(pay), set(len(p) for p in pay))
print('blk0 payload:', pay[0][:200].hex(' '))
def bits7(b):
    a=np.frombuffer(bytes(b),dtype=np.uint8)
    return np.unpackbits(a[:,None],axis=1)[:,1:].ravel()
def words(bits,n,signed,msbfirst=True):
    m=len(bits)//n; w=bits[:m*n].reshape(m,n)
    if not msbfirst: w=w[:,::-1]
    v=(w*(1<<np.arange(n-1,-1,-1))).sum(1).astype(np.int64)
    if signed: v=np.where(v>=1<<(n-1),v-(1<<n),v)
    else: v=v-(1<<(n-1))
    return v
data=b''.join(pay[1:40])
bits=bits7(data)
for n in (8,10,12,14,16,20,24):
  for s in (True,False):
    for mf in (True,False):
      v=words(bits,n,s,mf).astype(float)
      r=np.std(np.diff(v))/ (np.std(v)+1e-9)
      print(n,'signed' if s else 'offset','msb' if mf else 'lsb',round(r,3))
# 8-in-7 style: first byte holds MSBs
def eight7(b, msbfirstbyte=True):
    out=bytearray(); b=bytes(b)
    for i in range(0,len(b)-7,8):
        g=b[i:i+8]
        if msbfirstbyte:
            h=g[0]; 
            for k in range(7): out.append(g[1+k]|(((h>>(6-k))&1)<<7))
        else:
            h=g[7]
            for k in range(7): out.append(g[k]|(((h>>k)&1)<<7))
    return bytes(out)
for mfb in (True,False):
  o=eight7(data,mfb)
  for dt in ('>i2','<i2','i1'):
    v=np.frombuffer(o[:len(o)//2*2],dtype=dt).astype(float)
    print('8in7',mfb,dt,round(np.std(np.diff(v))/np.std(v),3))
