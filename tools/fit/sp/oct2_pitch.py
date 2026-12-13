import sys, numpy as np, soundfile as sf, shutil; sys.path.insert(0,'.')
from engine import ModalDrum, SR; from modal import onset
d='TOM_737_SPoctoban2_DRY7S'
def track(y):
    out=[]
    for t in np.arange(0.02,0.65,0.07):
        seg=y[int(t*SR):int((t+0.08)*SR)]; S=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),1<<15)); f=np.fft.rfftfreq(1<<15,1/SR); S[(f<80)|(f>2000)]=0
        i=np.argmax(S); out.append('%3.0f'%f[i])
    return ' '.join(out)
def eng(p,v):
    shutil.copy(p,'/tmp/o2.json'); m=ModalDrum('/tmp/o2.json',vel_range_db=0); m.strike(v); return m.render(int(0.8*SR))
print('time(s) ', ' '.join('%3.2f'%t for t in np.arange(0.02,0.65,0.07)))
for v in (1,3,5,7):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
    vel=1-(v-1)/6
    print(f'v{v} orig ',track(np.r_[x,np.zeros(SR)]))
    print(f'v{v} base ',track(eng(f'models_oct_v2_backup/{d}.json',vel)))
    print(f'v{v} v3   ',track(eng(f'models_oct_v3_experimental/{d}.json',vel)))
