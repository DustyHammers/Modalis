import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit'); sys.path.insert(0,'/home/claude/work/tomredo/tools')
from engine import ModalDrum, SR
from modal import onset
from glidescan import lspec
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); nl=len(m['layers']); out=[]
    for v in (1,2,4):
        l=m['layers'][v-1]; F=np.array(l['freq']);A=np.array(l['amp']);D=np.maximum(np.array(l['decay']),.3); f0=F[np.argmax(np.where(F<600,A**2/D,0))]
        top=f0*(1+l['glide_g'])*1.05; clu=(F>f0*0.9)&(F<max(top,f0*1.1))
        x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]; Sx=lspec(x,f0); r=[]
        for s in (0.0,0.5,1.0):
            mm=json.loads(json.dumps(m))
            for q in mm['layers']: w=np.array(q['glide_w']); w[~clu]*=s; q['glide_w']=w.tolist()
            json.dump(mm,open('/tmp/ws.json','w'))
            e=ModalDrum('/tmp/ws.json',variation=False,vel_range_db=0); e.strike(1-(v-1)/(nl-1)); y=e.render(int(0.5*SR)); y=y[onset(y):]
            Sy=lspec(y,f0); Sy=Sy-np.median(Sy-Sx); r.append(np.mean(np.abs(Sy-Sx)))
        out.append('v%d '%v+' '.join('%.2f'%q for q in r))
    print(d[4:],' | '.join(out),flush=True)
