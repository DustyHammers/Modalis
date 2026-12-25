import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import stft
def lspec(x,f0):
    f,t,Z=stft(x[:int(0.4*SR)],SR,nperseg=2048,noverlap=2048-128); S=20*np.log10(np.abs(Z)+1e-12)
    m=(f>0.7*f0)&(f<4000); S=S[m]; return np.maximum(S,S.max()-60)
if __name__=="__main__":
 for d in sys.argv[1:]:
     m=json.load(open(f'models/{d}.json')); nl=len(m['layers']); out=[]
     for v in (1,2,4):
         l=m['layers'][v-1]; F=np.array(l['freq']);A=np.array(l['amp']);D=np.maximum(np.array(l['decay']),.3); f0=F[np.argmax(np.where(F<600,A**2/D,0))]
         x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]; Sx=lspec(x,f0); r=[]
         for s in (0.6,0.8,1.0,1.2):
             e=ModalDrum(f'models/{d}.json',variation=False,vel_range_db=0,glide_amt=s); e.strike(1-(v-1)/(nl-1)); y=e.render(int(0.5*SR)); y=y[onset(y):]
             Sy=lspec(y,f0); Sy=Sy-np.median(Sy-Sx); r.append(np.mean(np.abs(Sy-Sx)))
         out.append('v%d '%v+' '.join('%.2f'%q for q in r))
     print(d[4:],' | '.join(out),flush=True)
