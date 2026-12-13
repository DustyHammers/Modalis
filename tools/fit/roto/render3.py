import sys, numpy as np, subprocess
sys.path.insert(0,'/home/claude/work/roto/tools')
import render as R, render2_rims as R2
import soundfile as sf
SR=44100; OUT='/home/claude/work/roto/out/ringC'
out=R.renders(); del out['RotoToms_2_rimshots']
out['RotoToms_2b_rimshots_rising']=R2.rims()
g=0.33668
for k,x in out.items():
    w='%s/%s_ringC.wav'%(OUT,k); y=x*g
    print(k,'%.1f s'%(len(x)/SR),'peak %.1f dBFS'%(20*np.log10(np.abs(y).max())), 'nan' if not np.isfinite(y).all() else '')
    sf.write(w,np.clip(y,-1,1),SR,subtype='PCM_16')
    subprocess.run(['ffmpeg','-y','-loglevel','error','-i',w,'-b:a','320k',w[:-4]+'.mp3'],check=True)
