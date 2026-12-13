import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
from cdd4 import block_bytes
ev=[e for e in events(sys.argv[1]) if e[0]=='sysex']
pay=[e[2][6:-1] for e in ev]
for b in (1,2,3):
    by=block_bytes(pay[b]); w=np.frombuffer(by[:1020],dtype='>i2')
    print('blk',b,'first',list(w[:12])); print('   last',list(w[-50:]))
    s=''.join(format(x,'07b') for x in pay[b]); print('   lastbits',s[-40:])
