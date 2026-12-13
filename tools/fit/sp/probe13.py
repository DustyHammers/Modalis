import sys, numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
pay=[e[2][6:-1] for e in events(sys.argv[1]) if e[0]=='sysex']
BB=[block_bytes(p)[:1020] for p in pay[1:]]
fig,ax=plt.subplots(3,3,figsize=(20,11)); ax=ax.ravel()
for i,k in enumerate(range(10,19)):
    a=np.frombuffer(BB[k][:928],dtype=np.int8).astype(float); b=np.frombuffer(BB[k+1][:928],dtype=np.int8).astype(float)
    ax[i].plot(np.arange(-200,0),a[-200:],'.-',lw=.6); ax[i].plot(np.arange(0,200),b[:200],'.-',lw=.6); ax[i].axvline(0,color='k')
    ax[i].set_title(f'boundary {k+1}->{k+2}')
plt.tight_layout(); plt.savefig('probe13.png',dpi=50)
