import sys,json,numpy as np
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); A=np.array([l['amp'] for l in m['layers']]); bad=0
    for i in range(len(A)-1):
        a,b=A[i],A[i+1]; big=np.maximum(a,b); small=np.minimum(a,b)
        bad+=int(np.sum((big>0.02*A[i:i+2].max())&(small<0.01*big)))
    print(d,'slots silent in one layer and loud in the next:',bad)
