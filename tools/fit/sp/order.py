import sys, numpy as np
sys.path.insert(0,'/home/claude/work'); from cdd4 import load, decode_block
name,L,h,B=load(sys.argv[1])
X=[decode_block(b) for b in B]
N=len(X)
ends=np.array([[x[-1],x[-1]-x[-2],np.std(x)] for x in X]); starts=np.array([[x[0],x[1]-x[0]] for x in X])
best=[]
for k in range(N):
    pred=ends[k,0]+ends[k,1]
    cost=np.abs(starts[:,0]-pred)/(ends[k,2]+1)+np.abs(starts[:,1]-ends[k,1])/(np.abs(ends[k,1])+ends[k,2]*0.05+1)
    cost[k]=1e9
    j=np.argsort(cost)[:3]; best.append(j)
    if k<40: print(k, 'best next', j, np.round(cost[j],3))
