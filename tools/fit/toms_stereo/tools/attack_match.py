"""Tom redo (2026-12-21): scale each layer's modelled stick attack (L and R) so the model's 1-12 kHz energy in the
first 12 ms, relative to its 50-500 Hz body (0-300 ms), matches the recording's. Attack only ever turned down.
Usage: attack_match.py IN_MODEL OUT_MODEL DRUM"""
import sys, json, copy, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype')
import engine as E
from scipy.signal import butter, sosfiltfilt
src,dst,drum=sys.argv[1:4]; SR=E.SR
m=json.load(open(src)); nl=len(m['layers'])
def on(y): e=np.abs(y); return max(0,int(np.argmax(e>0.1*e.max()))-44)
def bp(y,lo,hi): return sosfiltfilt(butter(4,[lo,hi],'band',fs=SR,output='sos'),y)
def en(y,a,b): s=y[int(a*SR):int(b*SR)]; return np.sum(s*s)
def meas(y): return en(bp(y,1000,12000),0,0.012), en(bp(y,50,500),0,0.3)
def scale_tr(l,g):
    for key in ('transient','transient_r'):
        t=l.get(key)
        if not t: continue
        for md in t.get('modes',[]): md[2]*=g
        for p in t.get('pulses',[]): p[2]*=g
        for b in t.get('burst',[]): b[0]*=g
def render(mm,vel):
    mm['articulations']['head']['layers']=mm['layers']; json.dump(mm,open('/tmp/_am_%s.json'%drum,'w'))
    d=E.ModalDrum('/tmp/_am_%s.json'%drum,restrike_damp=True,variation=False); d.strike(vel,'head'); L,R=d.render2(int(0.5*SR)); y=(L+R)/2; return y[on(y):]
gs=[]
for i in range(nl):
    v=i+1; x,_=sf.read(f'/home/claude/work/tomredo/wav/{drum}_v{v}.wav'); t0=json.load(open(f'/home/claude/work/tomredo/ana/{drum}_v{v}.json'))['t0']
    rc,rb=meas(x[max(0,t0-44):t0+int(0.5*SR)]); r=[]
    for g in (1.0,0.0):
        mm=copy.deepcopy(m); scale_tr(mm['layers'][i],g); r.append(meas(render(mm,1-i/(nl-1))))
    (c1,b1),(c0,b0)=r; g=float(np.sqrt(np.clip((rc/rb*b1-c0)/max(c1-c0,1e-20),0.0,1.0))); gs.append(g)
for l,g in zip(m['layers'],gs): scale_tr(l,g)
m['articulations']['head']['layers']=json.loads(json.dumps(m['layers']))
m['fix']=m.get('fix','')+' + stick attack matched to the recording per layer (tools/attack_match.py)'
json.dump(m,open(dst,'w')); print(drum,'attack per layer, hardest first (dB):',' '.join('%+.1f'%(20*np.log10(max(g,1e-3))) for g in gs))
