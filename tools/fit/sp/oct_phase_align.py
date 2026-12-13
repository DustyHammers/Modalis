"""For slots that are near-silent in a layer (< -20 dB of the same slot in a neighbouring layer), copy the neighbour's
phase. Inaudible at the layer itself; stops a random phase being used when the engine interpolates between layers."""
import sys, json, numpy as np
for d in sys.argv[1:]:
    p=f'models/{d}.json'; m=json.load(open(p)); L=m['layers']; nl=len(L)
    A=np.array([l['amp'] for l in L]); P=np.array([l['phase'] for l in L]); F=np.array([l['freq'] for l in L]); D=np.array([l['decay'] for l in L]); n=0
    for k in range(A.shape[1]):
        for i in range(nl):
            nbs=[j for j in (i-1,i+1) if 0<=j<nl]
            j=max(nbs,key=lambda q:A[q,k])
            if A[j,k]>0 and A[i,k]<0.1*A[j,k]:
                P[i,k]=P[j,k]; n+=1
                if A[i,k]==0: F[i,k]=F[j,k]; D[i,k]=D[j,k]
    for i,l in enumerate(L): l['phase']=P[i].tolist(); l['freq']=F[i].tolist(); l['decay']=D[i].tolist()
    json.dump(m,open(p,'w')); print(d,'phases aligned',n)
