import sys, json, soundfile as sf, numpy as np
from scipy.signal import butter, sosfiltfilt
def env_db(x,sr,lo,hi,win=0.01):
    sos=butter(4,[lo,hi],'bandpass',fs=sr,output='sos'); b=sosfiltfilt(sos,x); n=int(win*sr)
    e=np.sqrt(np.convolve(b**2,np.ones(n)/n,'same')); return 20*np.log10(e+1e-12)
def lin(d): return 10*np.log10(np.mean(10**(d/10)))
labels=['tension 0','tension .5','tension 1','wires off']
d=sys.argv[1]
for name in sys.argv[2:]:
    y,sr=sf.read(f'{d}/{name}.wav'); y=y.mean(1); ev=json.load(open(name+'.json'))['events']
    print(name)
    for i,(t,r,v) in enumerate(ev):
        if v!=127: continue
        x=y[int(t*sr):int(t*sr)+int(1.5*sr)]
        w=env_db(x,sr,3000,12000); h=env_db(x,sr,150,500); pk=w.max(); i0=np.argmax(w)
        t35=np.argmax(w[i0:]<pk-35)/sr
        ratio=lin(w[:int(.5*sr)])-lin(h[:int(.5*sr)])
        late=lin(w[int(.15*sr):int(.5*sr)])-lin(h[:int(.1*sr)])
        tone=h; th=np.argmax(tone[np.argmax(tone):]<tone.max()-30)/sr
        print('   %-10s wires -35 dB at %.2f s; wires vs tone (0-0.5 s) %+.1f dB; late wires vs head %+.1f dB; tone 150-500 Hz -30 dB at %.2f s'%(labels[i//2],t35,ratio,late,th))
