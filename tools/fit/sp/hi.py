import sys, numpy as np
sys.path.insert(0,'/home/claude/work'); from cdd4 import load
name,L,h,B=load(sys.argv[1])
print(name, [ (b[1016], b[1017], b[1018]) for b in B[:70]])
