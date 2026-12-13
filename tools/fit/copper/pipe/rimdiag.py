"""Rim shot: recording vs model. 1/3-octave levels in short windows (attack detail) and the high partials
(1.5-9 kHz, 15-120 ms): how many distinct peaks within 25 dB of the band's strongest, and the strongest few."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype'); sys.path.insert(0,'/home/claude/work')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import butter, sosfiltfilt, find_peaks
C=[1000*2**(k/3) for k in range(-9,13)]; WIN=[(0,.003),(.003,.01),(.01,.03),(.03,.1),(.1,.3)]
def lv(y):
    o=np.zeros((len(C),len(WIN)))
    for i,c in enumerate(C):
        z=sosfiltfilt(butter(2,[c/2**(1/6),min(c*2**(1/6),21000)],'band',fs=SR,output='sos'),y)
        for j,(a,b) in enumerate(WIN): o[i,j]=10*np.log10(np.mean(z[int(a*SR):int(b*SR)]**2)+1e-20)
    return o
def hp(y):
    s=y[int(.015*SR):int(.12*SR)]; N=1<<16; X=20*np.log10(np.abs(np.fft.rfft(s*np.hanning(len(s)),N))+1e-12); f=np.fft.rfftfreq(N,1/SR)
    m=(f>1500)&(f<9000); pk,_=find_peaks(X[m],distance=int(15/f[1]),prominence=6); top=X[m].max()
    good=[p for p in pk if X[m][p]>top-25]; o=sorted(good,key=lambda p:-X[m][p])[:8]
    return len(good), ' '.join('%.0f(%.0f)'%(f[m][p],X[m][p]-top) for p in sorted(o))
x,_=sf.read(sys.argv[2]); x=x[onset(x):][:int(.35*SR)]
e=ModalDrum(sys.argv[1],vel_range_db=0,variation=False); e.strike(1.0,art='rim'); y=e.render(int(.4*SR)); y=y[onset(y):][:len(x)]
y*=np.sqrt(np.sum(x**2)/np.sum(y**2))
d=lv(y)-lv(x)
print('model - recording, dB (rows 1/3 oct; windows 0-3, 3-10, 10-30, 30-100, 100-300 ms)')
for i,c in enumerate(C):
    if i%1==0: print('  %6.0f Hz '%c,' '.join('%+6.1f'%v for v in d[i]), '   rec level',' '.join('%5.0f'%v for v in lv(x)[i]-lv(x).max()))
print('high peaks 1.5-9 kHz within 25 dB: recording %d: %s'%hp(x)); print('                               model %d: %s'%hp(y))
