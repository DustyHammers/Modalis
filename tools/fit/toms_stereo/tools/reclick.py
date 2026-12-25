"""Each layer's 'click' (the first 20 ms of the recording beyond the modes, the target transient_fit.py models and then
deletes) recomputed against the model as it now is: the recording at its kept level (levels.py) minus the engine's
modes (no noise layer). Usage: reclick.py MODEL_DIR WAV_DIR drums..."""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
mdir,wdir=sys.argv[1],sys.argv[2]; info=json.load(open('layers_info.json'))
for d in sys.argv[3:]:
    path=f'{mdir}/{d}.json'; m=json.load(open(path)); nl=len(m['layers']); pk={l['v']:l['peak_dbfs'] for l in info[d]['layers']}; out=[]
    for i,l in enumerate(m['layers']):
        v=i+1; vel=1-i/(nl-1); g=10**(((pk[v]-pk[1])-(-30*(1-vel)**1.3))/20) if m.get('levels_kept') else 1.0
        x,_=sf.read(f'{wdir}/{d}_v{v}.wav'); t0=json.load(open(f'ana/{d}_v{v}.json'))['t0']
        e=ModalDrum(path,vel_range_db=0,variation=False,noise_mix=0,use_click=False); e.strike(vel); n=int(0.020*SR); y=e.render(n)
        c=g*x[t0:t0+n]-y; f=int(0.005*SR); c[-f:]*=np.linspace(1,0,f); l['click']=c.tolist(); l.pop('transient',None)
        out.append('v%d %.2f'%(v,np.sqrt(np.mean(c**2))/max(np.sqrt(np.mean((g*x[t0:t0+n])**2)),1e-9)))
    json.dump(m,open(path,'w')); print(mdir,d,'click/recording rms',' '.join(out),flush=True)
