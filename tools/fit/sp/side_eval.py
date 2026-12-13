import sys,numpy as np,soundfile as sf,shutil; sys.path.insert(0,'/home/claude/work')
import engine as N, engine_v9_before_noclick_bdc90c as OLD
from modal import onset
from scipy.signal import butter,sosfiltfilt
SR=44100; bands=[(100,400),(400,1000),(1000,3000),(3000,8000),(8000,16000)]; wins=[(0,.03),(.03,.15),(.15,.5)]
def lv(y,b,w): s=sosfiltfilt(butter(3,b,'band',fs=SR,output='sos'),y)[int(w[0]*SR):int(w[1]*SR)]; return 10*np.log10(np.mean(s**2)+1e-20)
def err(M,p,src,art,nl,**kw):
    E=[]
    for v in range(1,nl+1):
        x,_=sf.read(f'wav/{src}_v{v}.wav'); x=x[onset(x):]
        d=M.ModalDrum(p,vel_range_db=0,**kw); d.strike(1-(v-1)/(nl-1),art=art) if art!='head' else d.strike(1-(v-1)/(nl-1)); y=d.render(len(x)); y=y[onset(y):]; y=np.r_[y,np.zeros(len(x)-len(y))]
        rx=lv(x,(100,16000),(0,.1)); ry=lv(y,(100,16000),(0,.1))
        E.append([(lv(y,b,w)-ry)-(lv(x,b,w)-rx) for b in bands for w in wins])
    E=np.array(E); return np.sqrt(np.mean(E**2)),np.abs(E).max()
if __name__=='__main__':
    for src in sys.argv[1:]:
        a=err(OLD,f'models_side_click/{src}.json',src,'head',4); b=err(N,f'models/{src}.json',src,'head',4,variation=False)
        print(src,'band-level error vs original: recorded-click model rms %.1f max %.1f | fully modelled rms %.1f max %.1f'%(*a,*b))
