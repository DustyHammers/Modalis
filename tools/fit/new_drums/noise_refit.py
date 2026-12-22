"""Tom redo (2026-12-21): refit each layer's noise bands (L and R) to what the recording has that the model's tones
and stick attack don't: residual = recording channel - engine render of tones + attack (vel range 0, back at the wav's
level), bands from 180 Hz as stereo_fit.py, no ring-time cap, recorded layer levels as levels.py.
Usage: noise_refit.py IN_MODEL OUT_MODEL DRUM"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype')
import engine as E                        # the repo engine (tomredo/fit has an older engine.py)
sys.path.insert(0,'/home/claude/work/newdrums/fit')
from pipeline import band_env_model as _bem, NB_EDGES
import os
from scipy.signal import butter as _bu, sosfiltfilt as _sff
NW=os.environ.get('NWEIGHT','none')
def band_env_model(r,t0,frame=88):
    # new drums: as pipeline.band_env_model, the dB decay line fitted with each frame weighted by its level
    # (NWEIGHT=amp: by amplitude), so a band that sustains (the snare wires) isn't fitted to its quiet tail
    if NW=='none': return _bem(r,t0,frame)
    out=[]
    for lo,hi in zip(NB_EDGES[:-1],NB_EDGES[1:]):
        sos=_bu(4,[lo,min(hi,21000)],'band',fs=SR,output='sos'); y=_sff(sos,r[t0:])
        nf=len(y)//frame; e=np.sqrt(np.mean(y[:nf*frame].reshape(nf,frame)**2,1))+1e-9
        ldb=20*np.log10(e); pk=int(np.argmax(ldb[:int(0.15*SR/frame)]))
        seg=ldb[pk:]; end=np.argmax(seg<seg[0]-40) if np.any(seg<seg[0]-40) else len(seg); end=max(end,4)
        if NW=='amp0':      # the line from the hit (the engine's noise starts at its peak at the strike), not from the band's peak
            seg=ldb[:pk+end]; tt=np.arange(len(seg))*frame/SR; w=10**((seg-ldb[pk])/20)
            slope,icpt=np.polyfit(tt,seg,1,w=np.sqrt(w))
        else:
            tt=np.arange(end)*frame/SR; w=10**((seg[:end]-seg[0])/20)
            slope,icpt=np.polyfit(tt,seg[:end],1,w=np.sqrt(w))
        out.append(dict(lo=lo,hi=hi,peak_rms=float(10**(icpt/20)),t_peak=float(pk*frame/SR),decay=float(max(-slope/8.686,1.0))))
    return out
src,dst,drum=sys.argv[1:4]; SR=E.SR
m=json.load(open(src)); nl=len(m['layers'])
info=json.load(open('/home/claude/work/newdrums/layers_info.json'))[drum]['layers']; pk={q['v']:q['peak_dbfs'] for q in info}
g=np.array([10**(((pk[i+1]-pk[1])-(-30*(1-(1-i/(nl-1)))**1.3))/20) for i in range(nl)])
m['articulations']['head']['layers']=m['layers']; json.dump(m,open('/tmp/_nr_%s.json'%drum,'w'))
def on(y): e=np.abs(y); return int(np.argmax(e>0.1*e.max()))
for i,l in enumerate(m['layers']):
    v=i+1; t0=json.load(open(f'/home/claude/work/newdrums/ana/{drum}_v{v}.json'))['t0']
    d=E.ModalDrum('/tmp/_nr_%s.json'%drum,vel_range_db=0,restrike_damp=True,variation=False,noise_mix=0); d.strike(1-i/(nl-1),'head')
    YL,YR=d.render2(int(3.2*SR)); o=on(YL+YR)
    for ch,key,y in (('L','noise',YL),('R','noise_r',YR)):
        x,_=sf.read(f'/home/claude/work/newdrums/wav{ch}/{drum}_v{v}.wav'); n=len(x)-t0; ym=y[o:o+n]/g[i]
        r=x.copy(); r[t0:t0+len(ym)]-=ym
        nb=[b for b in band_env_model(r,t0) if b['lo']>=float(__import__('os').environ.get('NLO',180))]
        for b in nb: b['peak_rms']*=g[i]
        l[key]=nb
m['articulations']['head']['layers']=json.loads(json.dumps(m['layers']))
m['fix']=m.get('fix','')+' + noise bands refitted to the residual of the matched tones (tools/noise_refit.py)'
json.dump(m,open(dst,'w')); print('written',dst)
