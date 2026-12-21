"""The attack, engine (with its modelled transient and noise layer) against the recording: 1/3-octave band levels
(80 Hz-16 kHz) in 0-5, 5-20 and 20-60 ms, per layer: median and worst error (dB) over bands within 40 dB of the top."""
import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from modal import onset
from scipy.signal import butter,sosfiltfilt
B=[(80*2**(k/3),80*2**((k+1)/3)) for k in range(23)]; W=[(0,0.005),(0.005,0.02),(0.02,0.06)]
SOS=[butter(3,b,'band',fs=SR,output='sos') for b in B]
def lv(y): return np.array([[10*np.log10(np.mean(sosfiltfilt(s,y)[int(a*SR):int(b*SR)]**2)+1e-20) for a,b in W] for s in SOS])
mdir,wdir=sys.argv[1],sys.argv[2]; info=json.load(open('layers_info.json'))
for d in sys.argv[3:]:
    m=json.load(open(f'{mdir}/{d}.json')); pk={l['v']:l['peak_dbfs'] for l in info[d]['layers']}; out=[]
    for v in range(1,8):
        vel=1-(v-1)/6; g=10**(((pk[v]-pk[1])+30*(1-vel)**1.3)/20)
        x,_=sf.read(f'{wdir}/{d}_v{v}.wav'); t0=json.load(open(f'ana/{d}_v{v}.json'))['t0']; xs=g*x[t0:t0+int(0.2*SR)]
        e=ModalDrum(f'{mdir}/{d}.json',vel_range_db=0,variation=False); e.strike(vel); y=e.render(int(0.2*SR))
        Lx=lv(xs); Ly=lv(y); r=[]
        for w in range(3):
            ok=Lx[:,w]>Lx[:,w].max()-40; er=np.abs(Ly[ok,w]-Lx[ok,w]); r.append('%.1f/%.0f'%(np.median(er),er.max()))
        out.append('v%d %s'%(v,' '.join(r)))
    print(d[4:],' | '.join(out),flush=True)
