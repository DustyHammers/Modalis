import sys, numpy as np, subprocess
sys.path.insert(0,'/home/claude/work/roto/tools')
import render as R
import soundfile as sf
SR=44100; OUT=R.OUT; MD=R.MD
out={}
# 8" ring: as before, 1.3x and 1.6x the ring time; velocities .5 .8 1.0 each
ev=[]; t=0.3
for tag in ('', '_ring130', '_ring160'):
    for v in (0.5,0.8,1.0):
        ev.append((t,'%s/TOM_950_Roto_8tom%s.json'%(MD,tag),v,'head')); t+=1.1
    t+=0.8
out['RotoToms_5_8in_ring_A_B_C']=R.play(ev,t+1.0)
# rim shots alone, rising: .2 .4 .6 .8 1.0 on each drum; then head and rim side by side at .8
ev=[]; t=0.3
for n,_ in R.DRUMS:
    for v in (0.2,0.4,0.6,0.8,1.0):
        ev.append((t,R.tuned(n,0),v,'rim')); t+=0.7
    t+=0.8
for n,_ in R.DRUMS:
    for a in ('head','rim'):
        ev.append((t,R.tuned(n,0),0.8,a)); t+=0.8
    t+=0.4
out['RotoToms_2b_rimshots_rising']=R.play(ev,t+1.0)
g=0.33668   # the first renders' gain (recovered from the fill), so levels compare with them
ref=max(np.abs(x).max() for x in out.values())
for k,x in out.items():
    w='%s/%s.wav'%(OUT,k); y=x*g
    print(k,'peak %.1f dBFS'%(20*np.log10(np.abs(y).max())))
    sf.write(w,np.clip(y,-1,1),SR,subtype='PCM_16')
    subprocess.run(['ffmpeg','-y','-loglevel','error','-i',w,'-b:a','320k',w[:-4]+'.mp3'],check=True)
