import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
ev=[e for e in events(sys.argv[1]) if e[0]=='sysex']
pay=[e[2][6:-1] for e in ev]
bits=np.unpackbits(np.frombuffer(bytes(pay[0]),dtype=np.uint8)[:,None],axis=1)[:,1:].ravel()
by=np.packbits(bits[:len(bits)//8*8]).tobytes()
print(by[:24]); print(by[:120].hex(' '))
w=np.frombuffer(by[:200],dtype='>u2'); print(list(w[:60]))
w=np.frombuffer(by[:200],dtype='>u4'); print(list(w[:30]))
print('nblocks',len(pay), 'samples', (len(pay)-1)*510)
