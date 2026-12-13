import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
ev=[e for e in events(sys.argv[1]) if e[0]=='sysex']
pay=[e[2][6:-1] for e in ev]
p=pay[int(sys.argv[2])]
s=''.join(format(b,'07b') for b in p)
for i in range(0,700,70): print(s[i:i+70])
print('...')
s=''.join(format(b,'07b') for b in pay[-1])
for i in range(len(s)-1400,len(s),70): print(s[i:i+70])
