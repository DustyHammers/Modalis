import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import butter, sosfiltfilt, hilbert
from scipy.ndimage import uniform_filter1d
TS=[0.02,0.04,0.08,0.15,0.4]
def tr(x,fk,g):
    lo=fk*0.97; hi=fk*(1+g)*1.03
    sos=butter(2,[lo,hi],'band',fs=SR,output='sos'); a=hilbert(sosfiltfilt(sos,x))
    inst=uniform_filter1d(np.diff(np.unwrap(np.angle(a)))*SR/(2*np.pi),int(3*SR/fk))
    return [1200*np.log2(np.median(inst[int(t*SR)-30:int(t*SR)+30])/fk) for t in TS]
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=len(m['layers'])
    for v in (1,3):
        l=m['layers'][v-1]; F=np.array(l['freq']);A=np.array(l['amp']);D=np.maximum(np.array(l['decay']),.3);W=np.array(l['glide_w']); g=l['glide_g']
        f0=F[np.argmax(np.where(F<600,A**2/D,0))]
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        e=ModalDrum(f'models/{d}.json',variation=False); e.strike(1-(v-1)/(nl-1)); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
        E=A**2/(2*D)*(1-np.exp(-2*D*0.15)); E=np.where((F>2*f0)&(F<6*f0),E,0); res=[]
        for k in np.argsort(-E)[:12]:
            nb=np.where((F>F[k]*0.97)&(F<F[k]*(1+g)*1.03)&(E>0.25*E[k]))[0]
            if len(nb)>1: continue
            a=tr(x,F[k],g); b=tr(y,F[k],g)
            res.append('%.0fHz w%.1f rec %s mdl %s'%(F[k],W[k],'/'.join('%.0f'%q for q in a),'/'.join('%.0f'%q for q in b)))
            if len(res)==4: break
        print(d[4:],'v%d g%.2f :: '%(v,g)+' ;; '.join(res),flush=True)
