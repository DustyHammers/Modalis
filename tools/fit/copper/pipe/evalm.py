import os, sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype'); sys.path.insert(0,'/home/claude/work')
from engine import ModalDrum, SR; from modal import onset
from scipy.signal import butter, sosfiltfilt
OCT=[125,250,500,1000,2000,4000,8000,16000]; WIN=[(0,.03),(.03,.1),(.1,.3),(.3,.8)]
def bands(y):
    out=np.zeros((len(OCT),len(WIN)))
    for a,f in enumerate(OCT):
        s=sosfiltfilt(butter(3,[f/1.414,min(f*1.414,20000)],'band',fs=SR,output='sos'),y)
        for b,(t0,t1) in enumerate(WIN): out[a,b]=10*np.log10(np.mean(s[int(t0*SR):int(t1*SR)]**2)+1e-20)
    return out
def run(model, art, wavs):
    nl=len(wavs); errs=[]
    for i,w in enumerate(wavs):
        x,_=sf.read(w); x=x[onset(x):]
        e=ModalDrum(model,vel_range_db=0,variation=False); e.strike(1-i/(nl-1) if nl>1 else 1.0,art=art); y=e.render(len(x)+2000); y=y[onset(y):][:len(x)]
        bx=bands(x); tail=x[-int(0.25*SR):]; fl=bands(np.tile(tail,6))[:,1:2]; d=bands(y)-bx; ok=(bx>bx.max()-60)&(bx>fl+8)
        pk=20*np.log10(np.abs(y[:int(.03*SR)]).max()/np.abs(x[:int(.03*SR)]).max())
        errs.append(d)
        print(f'  {art} v{i+1}: band err rms {np.sqrt(np.mean(d[ok]**2)):.1f} dB, max {np.abs(d[ok]).max():.1f}; attack peak {pk:+.1f} dB; by window', ' '.join('%+.1f'%np.mean(d[:,b][ok[:,b]]) for b in range(len(WIN))))
    return errs
if __name__=='__main__':
    m=sys.argv[1]; h=sys.argv[2]; r=sys.argv[3]; nh=int(sys.argv[4])
    print(m); run(os.environ.get('MODELDIR','models')+f'/{m}.json','head',[f'wav/{h}_v{i}.wav' for i in range(1,nh+1)]); run(os.environ.get('MODELDIR','models')+f'/{m}.json','rim',[f'wav/{r}_v1.wav'])
