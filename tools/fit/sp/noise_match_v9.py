"""Match each noise band >= 1 kHz to the original over 30-100 ms and 100-300 ms (level + decay), measured through
the engine (full render, so modes + click are included). Snare wire buzz was coming out 3-10 dB low after the attack."""
import sys,os,json,numpy as np,soundfile as sf,shutil; sys.path.insert(0,'/home/claude/work')
from engine_v9_before_noclick_bdc90c import ModalDrum, SR; from modal import onset
from scipy.signal import butter,sosfiltfilt
W1,W2=(0.03,0.1),(0.1,0.3); DT=(np.mean(W2)-np.mean(W1))
def lv(y,lo,hi,w): s=sosfiltfilt(butter(3,[lo,min(hi,20000)],'band',fs=SR,output='sos'),y)[int(w[0]*SR):int(w[1]*SR)]; return 10*np.log10(np.mean(s**2)+1e-24)
for d in sys.argv[1:]:
    p=f'models/{d}.json'; m=json.load(open(p)); L=m['layers']; nl=len(L); rep=[]
    X=[]
    for i in range(nl):
        x,_=sf.read(f'wav/{d}_v{i+1}.wav'); X.append(x[onset(x):])
    for it in range(4):
        json.dump(m,open(f'/tmp/nm_{d}.json','w')); worst=0
        for i in range(nl):
            x=X[i]; e=ModalDrum(f'/tmp/nm_{d}.json',vel_range_db=0); e.strike(1-i/(nl-1)); y=e.render(len(x)+1000); y=y[onset(y):][:len(x)]
            for b in L[i]['noise']:
                if b['lo']<1000: continue
                e1=lv(y,b['lo'],b['hi'],W1)-lv(x,b['lo'],b['hi'],W1); e2=lv(y,b['lo'],b['hi'],W2)-lv(x,b['lo'],b['hi'],W2)
                worst=max(worst,abs(e1),abs(e2))
                d_old=b['decay']; d_new=float(np.clip(d_old-(e1-e2)/(DT*8.686)*0.8,6.91/1.0,6.91/0.03))
                b['decay']=d_new
                b['peak_rms']=float(b['peak_rms']*10**(-0.8*e1/20)*np.exp((d_new-d_old)*np.mean(W1)))
        rep.append('it%d worst %.1f dB'%(it,worst))
    m['fix']=m.get('fix','')+' + noise bands >=1 kHz level/decay matched (30-300 ms)'
    json.dump(m,open(p,'w')); print(d,' | '.join(rep))
