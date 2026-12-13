"""Head vs fixed (shell / air) partials from the originals' hardest hit: each strong partial cluster is followed
backwards in time from where it is steady (late) to just after the strike, frame to frame (no jumps between partials).
Head modes drop in pitch after the strike; shell and air-cavity modes stay put."""
import sys,json,numpy as np,soundfile as sf; sys.path.insert(0,'/home/claude/work')
from modal import onset
SR=44100
def peak(x,f0,t,bw):
    win=max(0.03,8.0/f0); n=int(win*SR); i=int(t*SR)-n//2
    if i<0 or i+n>len(x): return np.nan,0.0
    seg=x[i:i+n]*np.hanning(n); S=np.abs(np.fft.rfft(seg,1<<17)); f=np.fft.rfftfreq(1<<17,1/SR)
    m=(f>f0*(1-bw))&(f<f0*(1+bw))
    if not m.any(): return np.nan,0.0
    k=np.argmax(np.where(m,S,0))
    a,b,c=np.log(S[k-1:k+2]+1e-20); d=0.5*(a-c)/(a-2*b+c) if (a-2*b+c)!=0 else 0
    return f[k]+d*(f[1]-f[0]),S[k]
def clusters(F,A,D,fmax=2500,tol=0.03,ntop=40):
    sc=A*np.exp(-D*0.08); idx=[k for k in np.argsort(-sc) if A[k]>0 and F[k]<fmax][:ntop]
    cl=[]
    for k in sorted(idx,key=lambda k:F[k]):
        if cl and F[k]/cl[-1]['f']-1<tol: cl[-1]['k'].append(k); continue
        cl.append({'f':F[k],'k':[k]})
    for c in cl:
        w=np.array([sc[k] for k in c['k']]); c['f']=float(np.sum(w*F[c['k']])/np.sum(w)); c['w']=float(np.sum(w))
    return cl
def analyse(name,layer=1):
    m=json.load(open(f'models/{name}.json')); arts=m.get('articulations')
    L=(arts['head']['layers'] if arts else m['layers'])[layer-1]; src=arts['head']['source'] if arts else name
    x,_=sf.read(f'wav/{src}_v{layer}.wav'); x=x[onset(x):]
    F=np.array(L['freq']);A=np.array(L['amp']);D=np.array(L['decay'])
    dur=len(x)/SR; res=[]
    for c in clusters(F,A,D):
        t_late=min(0.32,dur-0.06-max(0.03,8.0/c['f'])/2); t_early=max(0.015,max(0.03,8.0/c['f'])/2)
        if t_late<=t_early+0.05: continue
        fl,al=peak(x,c['f'],t_late,0.02)
        if not np.isfinite(fl): continue
        f=fl; ts=np.arange(t_late,t_early,-0.004); ok=True
        for t in ts[1:]:
            fn,an=peak(x,f,t,0.025)
            if not np.isfinite(fn) or an<=0: ok=False; break
            f=fn
        if ok: res.append(dict(f=c['f'],late=fl,early=f,glide=f/fl-1,slots=c['k'],w=c['w']))
    return res
if __name__=='__main__':
    for name in sys.argv[1:]:
        r=analyse(name); g0=max(r,key=lambda d:d['w'])
        print('%s  glide of strongest partial (%.0f Hz): %+.1f%%'%(name,g0['f'],100*g0['glide']))
        print('   '+'  '.join('%.0f:%+.1f%%'%(d['f'],100*d['glide']) for d in r))
