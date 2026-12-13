import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
ev=[e for e in events(sys.argv[1]) if e[0]=='sysex']
pay=[e[2][6:-1] for e in ev]
bits=np.unpackbits(np.frombuffer(bytes(pay[0]),dtype=np.uint8)[:,None],axis=1)[:,1:].ravel()
by=np.packbits(bits[:len(bits)//8*8]).tobytes()
for i in range(0,len(by),32):
    seg=by[i:i+32]
    if any(seg): print(f'{i:4x}', seg.hex(' '))
