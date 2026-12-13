"""Where a model differs from its recording: 1/6-octave levels in time windows, the 5 ms envelope, and the
pitch structure (strongest peaks 100-1500 Hz, 20-300 ms)."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype'); sys.path.insert(0,'/home/claude/work')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import butter, sosfiltfilt, find_peaks
C=[125*2**(k/6) for k in range(0,40) if 125*2**(k/6)<14000]; WIN=[(0,.01),(.01,.03),(.03,.06),(.06,.12),(.12,.25),(.25,.5)]
def lv(y):
    out=np.zeros((len(C),len(WIN)))
    for i,c in enumerate(C):
        z=sosfiltfilt(butter(2,[c/2**(1/12),c*2**(1/12)],'band',fs=SR,output='sos'),y)
        for j,(a,b) in enumerate(WIN): out[i,j]=10*np.log10(np.mean(z[int(a*SR):int(b*SR)]**2)+1e-20)
    return out
def peaks(y):
    s=y[int(.02*SR):int(.3*SR)]; N=1<<17; X=20*np.log10(np.abs(np.fft.rfft(s*np.hanning(len(s)),N))+1e-12); f=np.fft.rfftfreq(N,1/SR)
    m=(f>100)&(f<1500); pk,_=find_peaks(X[m],distance=int(6/f[1])); o=np.argsort(-X[m][pk])[:10]
    return sorted((f[m][pk][i],X[m][pk][i]-X[m].max()) for i in o)
def run(model,art,v,wav):
    x,_=sf.read(wav); x=x[onset(x):][:int(.6*SR)]
    e=ModalDrum(model,vel_range_db=0,variation=False); e.strike(v,art=art); y=e.render(int(.62*SR)); y=y[onset(y):][:len(x)]
    y=y*np.sqrt(np.sum(x[:int(.03*SR)]**2)/np.sum(y[:int(.03*SR)]**2))
    d=lv(y)-lv(x); ok=lv(x)>lv(x).max()-50
    print(wav.split('/')[-1], art, 'v%.2f'%v)
    print('  1/6-oct error by window (median |dB|):',' '.join('%.1f'%np.median(np.abs(d[:,j][ok[:,j]])) for j in range(len(WIN))))
    for lo,hi in ((125,400),(400,1200),(1200,4000),(4000,14000)):
        s=[i for i,c in enumerate(C) if lo<=c<hi]; print('   %5d-%5d Hz mean err by window:'%(lo,hi),' '.join('%+5.1f'%np.mean(d[s,j]) for j in range(len(WIN))))
    ex=np.sqrt(np.convolve(x**2,np.ones(220)/220,'same')); ey=np.sqrt(np.convolve(y**2,np.ones(220)/220,'same'))
    print('  envelope dB at 2,5,10,20,40,80,160,320 ms: rec',' '.join('%.0f'%(20*np.log10(ex[int(t*SR)]/ex.max())) for t in (.002,.005,.01,.02,.04,.08,.16,.32)),' model',' '.join('%.0f'%(20*np.log10(ey[int(t*SR)]/ey.max())) for t in (.002,.005,.01,.02,.04,.08,.16,.32)))
    print('  peaks rec  ',' '.join('%.0f(%.0f)'%p for p in peaks(x))); print('  peaks model',' '.join('%.0f(%.0f)'%p for p in peaks(y)))
for spec in sys.argv[1:]:
    m,a,v,w=spec.split('@'); run(m,a,float(v),w)
