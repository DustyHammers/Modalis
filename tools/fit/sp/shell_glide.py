"""Which partials are head modes? In the originals' hardest hits, head modes drop in pitch after the strike (tension
modulation); shell and air-cavity modes don't. Measure each strong model partial's early-vs-late frequency."""
import sys,json,numpy as np,soundfile as sf; sys.path.insert(0,'/home/claude/work')
from modal import onset
SR=44100
def track(x,f0,t,win=0.04,bw=0.06):
    n=int(win*SR); i=int(t*SR); seg=x[i:i+n]
    if len(seg)<n: return np.nan,0
    S=np.abs(np.fft.rfft(seg*np.hanning(n),1<<17)); f=np.fft.rfftfreq(1<<17,1/SR)
    m=(f>f0*(1-bw))&(f<f0*(1+bw)); k=np.argmax(np.where(m,S,0))
    if 0<k<len(S)-1:
        a,b,c=np.log(S[k-1:k+2]+1e-20); d=0.5*(a-c)/(a-2*b+c); fk=f[k]+d*(f[1]-f[0])
    else: fk=f[k]
    return fk,S[k]
def analyse(name,layer=1,early=0.012,late_frac=0.55,ntop=24):
    m=json.load(open(f'models/{name}.json')); L=(m['articulations']['head']['layers'] if 'articulations' in m else m['layers'])[layer-1]
    x,_=sf.read(f'wav/{name if not name.endswith("_shared") else m["articulations"]["head"]["source"]}_v{layer}.wav'); x=x[onset(x):]
    dur=len(x)/SR; late=min(0.35,dur*late_frac)
    F=np.array(L['freq']);A=np.array(L['amp']);D=np.array(L['decay'])
    score=A*np.exp(-D*0.05)*(F<2500)
    out=[]
    for k in np.argsort(-score)[:ntop]:
        if A[k]<=0: continue
        fe,ae=track(x,F[k],early); fl,al=track(x,F[k],late)
        if not np.isfinite(fe) or ae<1e-9 or al<1e-9: continue
        out.append((F[k],fe/fl-1,k))
    return sorted(out)
if __name__=='__main__':
    for name in sys.argv[1:]:
        r=analyse(name); g=[gl for f,gl,k in r]; gmax=max(g) if g else 0
        print(name,'  (early 12-52 ms vs late; glide % per partial)')
        print('   '+'  '.join('%.0f:%+.1f%%'%(f,100*gl) for f,gl,k in r))
