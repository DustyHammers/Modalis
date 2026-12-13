import sys, numpy as np
sys.path.insert(0,'/home/claude/work'); from cdd4 import load, decode_block
name,L,h,B=load(sys.argv[1])
errs=[];
for k in range(len(B)-1):
    x=decode_block(B[k]); xn=decode_block(B[k+1])
    pred=2*x[-1]-x[-2]; errs.append((xn[0]-pred)/ (np.std(x)+1))
errs=np.abs(errs); print(name,'boundary jump/std: median %.3f 90pct %.3f'%(np.median(errs),np.percentile(errs,90)))
