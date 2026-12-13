import sys, numpy as np
sys.path.insert(0,'/home/claude/work'); from cdd4 import load, decode_block
name,L,h,B=load(sys.argv[1])
X=[decode_block(b) for b in B]
for k in range(8,20):
    if B[k][1016]!=B[k+1][1016]: continue
    a,b=X[k],X[k+1]; best=[]
    for ov in range(1,120):
        e=np.sqrt(np.mean((a[-ov:][:min(ov,44)]-b[:min(ov,44)])**2))/np.std(a)
        best.append((e,ov))
    best.sort(); print(k,'hi',B[k][1016],'best overlaps',[(round(e,3),o) for e,o in best[:4]])
