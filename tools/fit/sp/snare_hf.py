import sys,numpy as np,soundfile as sf,shutil; sys.path.insert(0,'.')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import butter,sosfiltfilt
B=[(150,400),(400,1000),(1000,2000),(2000,4000),(4000,8000),(8000,16000)]
def lv(y,b,a,c): s=sosfiltfilt(butter(3,b,'band',fs=SR,output='sos'),y)[int(a*SR):int(c*SR)]; return 10*np.log10(np.mean(s**2)+1e-20)
for p in sys.argv[1:]:
    d=p.split('/')[-1][:-5]; shutil.copy(p,'/tmp/sh.json'); print(p, 'bands',B)
    for v in (1,3,5,7):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        m=ModalDrum('/tmp/sh.json',vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(x)); y=y[onset(y):]; y=np.r_[y,np.zeros(len(x)-len(y))]
        rx=lv(x,(150,16000),0,.05); ry=lv(y,(150,16000),0,.05)
        print('  v%d'%v,' | '.join('%g-%g: '%w+' '.join('%+5.1f'%((lv(y,b,*w)-ry)-(lv(x,b,*w)-rx)) for b in B) for w in ((0,.03),(.03,.1),(.1,.3),(.3,.6))))
