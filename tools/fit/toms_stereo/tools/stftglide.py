import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
def ptrack(x,fm,ts,win=0.030):
    out=[]; n=int(win*SR); N=1<<16; f=np.fft.rfftfreq(N,1/SR)
    for t in ts:
        a=int(t*SR); s=x[a:a+n]*np.hanning(n); S=np.abs(np.fft.rfft(s,N)); m=(f>fm*0.95)&(f<fm*1.45); i=np.argmax(np.where(m,S,0)); out.append(f[i])
    return np.array(out)
TS=[0.0,0.01,0.02,0.03,0.05,0.07,0.1,0.15,0.2,0.3,0.5]
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=7
    for v in (1,2,3,5):
        l=m['layers'][v-1]; F=np.array(l['freq']);A=np.array(l['amp']);D=np.maximum(np.array(l['decay']),.3); fm=F[np.argmax(np.where(F<600,A**2/D,0))]
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(f'models/{d}.json',variation=False,vel_range_db=0); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)); y=y[onset(y):]
        rx=ptrack(x,fm,TS); ry=ptrack(y,fm,TS); ref=ptrack(x,fm,[1.2])[0]
        c=lambda r: ' '.join('%4.0f'%(1200*np.log2(q/ref)) for q in r)
        print(d[4:],'v%d g%.2f tau%.3f'%(v,l['glide_g'],l['glide_tau']),'rec',c(rx),'| mdl',c(ry))
