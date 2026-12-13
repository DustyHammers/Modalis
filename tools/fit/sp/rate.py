import sys, glob, numpy as np
from collections import defaultdict
sys.path.insert(0,'/home/claude/work'); from cdd4 import load, decode_block
res=defaultdict(list)
for f in sys.argv[1:]:
    name,L,h,B=load(f)
    X=[decode_block(b) for b in B]
    for k in range(len(B)-1):
        h0,h1=B[k][1016],B[k+1][1016]
        if h1<=h0: continue
        a,b=X[k],X[k+1]
        if np.std(b[:44])<200: continue
        best=(1e9,0,0)
        for ratio in np.arange(1.0,2.0,0.002):
            for start in np.arange(870,890,0.25):
                pos=start+np.arange(44)*ratio
                if pos[-1]>927: break
                e=np.sqrt(np.mean((np.interp(pos,np.arange(928),a)-b[:44])**2))/np.std(b[:44])
                if e<best[0]: best=(e,ratio,start)
        res[(h0,h1)].append(best)
for key in sorted(res):
    v=np.array(res[key]); good=v[v[:,0]<0.1]
    print(key,'n=%d good=%d ratio=%.4f sd=%.4f start=%.2f  err=%.3f'%(len(v),len(good),good[:,1].mean() if len(good) else 0,good[:,1].std() if len(good) else 0,good[:,2].mean() if len(good) else 0,np.median(v[:,0])))
