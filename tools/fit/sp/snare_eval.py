import sys,numpy as np,soundfile as sf,shutil; sys.path.insert(0,'.')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import butter,sosfiltfilt,hilbert
from oct_refit_lib import peaks
def cent(y,a,b):
    seg=y[int(a*SR):int(b*SR)]; S=np.abs(np.fft.rfft(seg*np.hanning(len(seg))))**2; f=np.fft.rfftfreq(len(seg),1/SR); return (S*f).sum()/S.sum()
def domf(y,a,b):
    seg=y[int(a*SR):int(b*SR)]; S=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),1<<16)); f=np.fft.rfftfreq(1<<16,1/SR); S[(f<80)|(f>3000)]=0; return f[np.argmax(S)]
def env(y,f,bw=0.03): return np.abs(hilbert(sosfiltfilt(butter(3,[f*(1-bw),f*(1+bw)],'band',fs=SR,output='sos'),y)))
for p in sys.argv[1:]:
    d=p.split('/')[-1][:-5]; shutil.copy(p,'/tmp/se.json'); r=[]; E=[]
    for v in range(1,8):
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]
        m=ModalDrum('/tmp/se.json',vel_range_db=0); m.strike(1-(v-1)/6); y=m.render(len(x)); y=y[onset(y):]; y=np.r_[y,np.zeros(len(x)-len(y))]
        b=min(len(x)/SR-0.12,0.8)
        for f in peaks(x,0.05,b,6):
            ex,ey=env(x,f),env(y,f)
            for a,c in ((0.02,0.1),(0.1,0.3),(0.3,b)):
                i,j=int(a*SR),int(c*SR); E.append(10*np.log10(np.mean(ey[i:j]**2)+1e-20)-10*np.log10(np.mean(ex[i:j]**2)+1e-20))
        r.append('v%d %4.0f/%4.0f %3.0f/%3.0f'%(v,cent(x,.06,.25),cent(y,.06,.25),domf(x,.06,.25),domf(y,.06,.25)))
    pk=[]
    for v in np.linspace(0.02,1,40):
        m=ModalDrum('/tmp/se.json',vel_range_db=0); m.strike(float(v)); yy=m.render(int(.1*SR)); pk.append(20*np.log10(np.abs(yy[:882]).max()))
    E=np.array(E); print(p,'| peak-band err rms %.1f max %.1f | attack peak %.1f..%.1f dB'%(np.sqrt(np.mean(E**2)),np.abs(E).max(),min(pk),max(pk)))
    print('   sustain centroid & dominant orig/eng:',' | '.join(r))
