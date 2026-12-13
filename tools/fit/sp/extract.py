import sys, os, glob, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work'); from cdd4 import load
src=sys.argv[1]; out=sys.argv[2]; os.makedirs(out,exist_ok=True)
files=sorted(glob.glob(src+'/KICK/*SP*')+glob.glob(src+'/SNRE/*SP*')+glob.glob(src+'/TOM/*SP*'))
for f in files:
    if 'KICK_705 SPkick1' in f: continue   # byte-identical duplicate of KICK_705 SPkick2
    name,layers,h,_=load(f)
    base=name.replace(' ','_').replace('__','_')
    pk=[float(np.max(np.abs(l))) for l in layers]
    print(f'{base:28s} L={len(layers)} dur={[round(len(l)/44100,2) for l in layers]} pk={[round(p,2) for p in pk]}')
    for i,l in enumerate(layers): sf.write(f'{out}/{base}_v{i+1}.wav',l,44100,subtype='FLOAT')
