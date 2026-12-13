import sys, numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
ev=[e for e in events(sys.argv[1]) if e[0]=='sysex']
pay=[e[2][6:-1] for e in ev]
B=[np.frombuffer(block_bytes(p)[:1020],dtype=np.int8).astype(float) for p in pay[1:7]]
W=[np.frombuffer(block_bytes(p)[:1020],dtype='>i2').astype(float) for p in pay[1:7]]
fig,ax=plt.subplots(4,1,figsize=(20,14))
pcm=np.concatenate([b[:928] for b in B]); ax[0].plot(pcm,lw=.6); ax[0].set_title('bytes 0..927 as int8 PCM, blocks 1-6')
ax[1].plot(np.cumsum(pcm),lw=.6); ax[1].set_title('cumsum (delta hypothesis)')
t16=np.concatenate([w[464:] for w in W]); ax[2].plot(t16,'.-',lw=.6); ax[2].set_title('words 464..509 int16 per block')
ax[3].plot(np.concatenate(B),lw=.5); ax[3].set_title('all 1020 bytes int8')
plt.tight_layout(); plt.savefig('probe7.png',dpi=50)
for k in range(6): print(k+1, list(W[k][458:]))
