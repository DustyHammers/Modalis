import sys, numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
sys.path.insert(0,'/home/claude/work'); from cdd4 import load, decode_block
name,L,h,B=load(sys.argv[1])
X=np.concatenate([decode_block(b) for b in B[:12]])
fig,ax=plt.subplots(2,1,figsize=(20,8))
ax[0].plot(X,lw=.6); [ax[0].axvline(928*i,color='r',lw=.5) for i in range(12)]
k=5; seg=X[928*k-150:928*k+150]; ax[1].plot(np.arange(-150,150),seg,'.-',lw=.6); ax[1].axvline(0,color='r'); ax[1].axvline(44,color='g')
plt.tight_layout(); plt.savefig('viz2.png',dpi=50)
print(h[0x300:0x3f0].hex())
