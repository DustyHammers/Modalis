"""A slot nearly silent in one layer but clearly there in the next (least squares can leave one so) is raised to
-30 dB of its louder neighbour, so the engine's log interpolation between layers can't make it vanish."""
import sys,json,numpy as np
for d in sys.argv[1:]:
    p=f'models/{d}.json'; m=json.load(open(p)); L=m['layers']; A=np.array([l['amp'] for l in L]); n=0
    for i in range(len(A)):
        nb=[A[j] for j in (i-1,i+1) if 0<=j<len(A)]; mx=np.max(nb,axis=0)
        low=(mx>0.02*A[max(0,i-1):i+2].max())&(A[i]<0.0316*mx); A[i,low]=0.0316*mx[low]; n+=int(low.sum())
    for i,l in enumerate(L): l['amp']=A[i].tolist()
    json.dump(m,open(p,'w')); print(d,'raised',n)
