"""Tom redo experiment (2026-12-20): a stereo tom. The recordings are stereo (direct mics and an overhead pair), and
on the 10" the main pair beats out of step in L and R, so a listener hears about half the beating of either channel
or the mono sum. Same modes for both channels (frequencies, decays, glide and glide weights from the mono fit);
each channel gets its own amplitude and phase per mode (ridge least squares, the engine's phase model, 3 s) and its
own noise layer from its residual. The layers' recorded levels are applied as in levels.py.
Writes models_L/<drum>.json and models_R/<drum>.json (same file name, so the engine's hit variation is the same)."""
import sys, os, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
from pipeline import band_env_model
from glidew import Layer
def run(drum,pre_dir='/tmp/rb/prelevel',post_dir='models'):
    pre=json.load(open(f'{pre_dir}/{drum}.json')); post=json.load(open(f'{post_dir}/{drum}.json')); nl=len(pre['layers'])
    for ch in ('L','R'):
        m=json.loads(json.dumps(pre)); os.makedirs(f'models_{ch}',exist_ok=True); tmp=f'/tmp/st_{ch}/{drum}.json'; os.makedirs(os.path.dirname(tmp),exist_ok=True)
        on=np.any([np.array(l['amp'])>0 for l in m['layers']],axis=0); rep=[]
        for i,l in enumerate(m['layers']):
            v=i+1; x,_=sf.read(f'wav{ch}/{drum}_v{v}.wav'); t0=json.load(open(f'ana/{drum}_v{v}.json'))['t0']
            w=np.array(l['glide_w']); ly=Layer(x,t0,l,on,w,3.0); e,c=ly.err()
            A=np.zeros(len(w)); P=np.zeros(len(w)); A[ly.on]=np.hypot(c[0::2],c[1::2]); P[ly.on]=np.arctan2(-c[1::2],c[0::2])
            l.update(amp=A.tolist(),phase=P.tolist())
            # this channel's noise layer from its residual against its modes
            json.dump(m,open(tmp,'w'))
            en=ModalDrum(tmp,vel_range_db=0,variation=False,noise_mix=0,use_click=False); en.strike(1-i/(nl-1))
            ym=en.render(len(x)-t0+int(0.05*SR)); ym=ym[onset(ym):][:len(x)-t0]; r=x-np.r_[np.zeros(t0),ym,np.zeros(len(x)-t0-len(ym))]
            nb=[b for b in band_env_model(r,t0) if b['lo']>=180]
            for b in nb: b['decay']=max(b['decay'],6.91/0.35)
            l['noise']=nb; rep.append('v%d %.2f'%(v,e))
        # the recorded layer levels, as levels.py applied to the mono model (the same gain per layer)
        for l,lp,lq in zip(m['layers'],pre['layers'],post['layers']):
            k=int(np.argmax(lp['amp'])); g=lq['amp'][k]/lp['amp'][k]
            l['amp']=(np.array(l['amp'])*g).tolist()
            for b in l['noise']: b['peak_rms']*=g
        m['levels_kept']=True; m['fix']=m.get('fix','')+f' + stereo experiment: channel {ch} (tools/stereo_fit.py)'
        json.dump(m,open(f'models_{ch}/{drum}.json','w')); print(drum,ch,'3 s residual',' '.join(rep),flush=True)
if __name__=='__main__':
    for d in sys.argv[1:]: run(d)
