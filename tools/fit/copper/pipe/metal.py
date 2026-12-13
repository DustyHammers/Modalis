"""How tonal (metallic) the highs are: per window, in 1.5-3, 3-6, 6-12 kHz, the band's level and its peakiness
(mean of the top 2 % FFT bins over the median, dB) - recording vs model."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype'); sys.path.insert(0,'/home/claude/work')
from engine import ModalDrum, SR; from modal import onset
BANDS=[(1500,3000),(3000,6000),(6000,12000)]; WIN=[(0.0,0.02),(0.02,0.1),(0.1,0.3)]
def stats(y):
    out=[]
    for t0,t1 in WIN:
        s=y[int(t0*SR):int(t1*SR)]; N=1<<15; X=np.abs(np.fft.rfft(s*np.hanning(len(s)),N))**2; f=np.fft.rfftfreq(N,1/SR)
        row=[]
        for lo,hi in BANDS:
            b=X[(f>=lo)&(f<hi)]; top=np.sort(b)[-max(3,len(b)//50):]
            row.append((10*np.log10(b.sum()+1e-30),10*np.log10(top.mean()/np.median(b))))
        out.append(row)
    return out
def model(path,art,v):
    e=ModalDrum(path,vel_range_db=0,variation=False); e.strike(v,art=art); y=e.render(int(.5*SR)); return y[onset(y):]
if __name__=='__main__':
    rec=sys.argv[1]; x,_=sf.read(rec); x=x[onset(x):]
    ref=np.abs(x).max()
    for name,y in [('recording',x)]+[(p.split('/')[-2]+'/'+p.split('/')[-1][:12]+':'+a, model(p,a,1.0)) for p,a in [q.split('@') for q in sys.argv[2:]]]:
        S=stats(y/np.abs(y).max()*ref)
        print(f'{name:34s}', ' | '.join(' '.join(f'{lv:5.0f}/{pk:4.1f}' for lv,pk in row) for row in S))
