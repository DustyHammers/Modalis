"""Tom redo (2026-12-21), v2 of hf_prune.py: the same check, with low tones (below 600 Hz) compared over 20 ms-1.5 s
and allowed to ring longer (at most twice their fitted ring time, never louder at the start) where the recording
rings longer at their pitch; tones from 600 Hz up as before (20-600 ms, only cut or shortened).
Original notes: check each high head tone against the recording. Per layer, the engine renders the exact
layer; for each tone above FCUT the narrow band around it (STFT bins within +-1.5 bins, 93 ms frames, 20-450 ms after
the hit, both signals relative to their own 50-500 Hz body) is compared with the recording's. Where the model rings
louder, the tone's level is cut by the excess at the start and its decay shortened by the growth of the excess
(only ever down / shorter; at most 30 dB). Repeated a few passes, since neighbouring tones share bands.
Usage: hf_prune.py IN_MODEL OUT_MODEL DRUM [FCUT]"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/kit79/prototype')
import engine as E
from scipy.signal import stft
src,dst,drum=sys.argv[1:4]; FCUT=float(sys.argv[4]) if len(sys.argv)>4 else 1000.0
FPROT=float(sys.argv[5]) if len(sys.argv)>5 else 0.0
SR=E.SR; NHEAD=128; NPER=4096; HOP=441; T0=0.02; FLOW=600.0
m=json.load(open(src)); nl=len(m['layers'])
def on(y): e=np.abs(y); return int(np.argmax(e>0.1*e.max()))
def spec(y):
    f,t,Z=stft(y[:int(1.8*SR)],SR,nperseg=NPER,noverlap=NPER-HOP); P=np.abs(Z)**2
    return f,t,P      # new drums: absolute (model at velocity range 0 back at the wav's level), no body normalisation
def render(mm,vel,path=None):
    path=path or '/tmp/_prune_%s.json'%drum
    mm['articulations']['head']['layers']=mm['layers']   # the engine strikes 'head' from the articulation table
    json.dump(mm,open(path,'w')); d=E.ModalDrum(path,vel_range_db=0,restrike_damp=True,variation=False); d.strike(vel,'head'); L,R=d.render2(int(1.9*SR)); y=(L+R)/2/G[int(round((1-vel)*(nl-1)))]; return y
info=json.load(open('/home/claude/work/newdrums/layers_info.json'))[drum]['layers']; pk={q['v']:q['peak_dbfs'] for q in info}
G=np.array([10**(((pk[i+1]-pk[1])-(-30*(1-(1-i/(nl-1)))**1.3))/20) for i in range(nl)])
rec={}
for i in range(nl):
    v=i+1; xl,_=sf.read(f'/home/claude/work/newdrums/wavL/{drum}_v{v}.wav'); xr,_=sf.read(f'/home/claude/work/newdrums/wavR/{drum}_v{v}.wav'); x=(xl+xr)/2; t0=json.load(open(f'/home/claude/work/newdrums/ana/{drum}_v{v}.json'))['t0']
    rec[i]=spec(x[t0:])
D0=[np.array(l['decay']) for l in m['layers']]
for it in range(4):
    tot=[]
    for i in range(nl):
        l=m['layers'][i]; fr,tr,Pr=rec[i]; fm,tm,Pm=spec(render(m,1-i/(nl-1))); n=min(Pr.shape[1],Pm.shape[1])
        df=fm[1]; cut=0
        for k in range(NHEAD):
            f=l['freq'][k]
            if f<=FCUT or l['amp'][k]<=0: continue
            low=f<FLOW
            ts=max(T0,2.5*l['glide_tau']) if (f<=1000 and l['glide_w'][k]>0 and l['glide_g']>0.03) else T0   # gliding tones: compare once the glide has settled
            te=1.5 if low else 0.6; ts=min(ts,0.5*te)
            sel=(tm[:n]>=ts)&(tm[:n]<=te); tt=tm[:n][sel]
            if sel.sum()<4: continue
            j=int(round(f/df)); b=slice(j-1,j+2)
            em=10*np.log10(Pm[b,:n][:,sel].sum(0)+1e-30); er=10*np.log10(Pr[b,:n][:,sel].sum(0)+1e-30)
            w=em>em.max()-40
            if w.sum()<3: continue
            r=em-er; s,c=np.polyfit(tt[w],r[w],1)
            a_db=max(min(c+s*tt[w][0],30.0),0.0)          # excess at the first significant frame
            grow=max(s,0.0)                                 # dB/s the model outlasts the recording
            if f<FPROT and __import__('os').environ.get('PMODE','shorten')=='main':
                if abs(f/float(m['f0'])-1)<0.1: a_db=0.0     # new drums (Kick 1): the main note never cut, only shortened by its growth
            elif f<FPROT and a_db>0:                        # new drums: low tones (the kick's body) only shortened, never cut:
                grow=max(grow,0.0)+a_db/max(tt[w][0],0.02); a_db=0.0   # the excess at the first frame becomes a faster decay from the hit
            longer=0.0
            if low and s<-3.0 and c+s*tt[w][0]<=3.0: longer=min(-s,30.0)*0.5     # recording rings longer here: half the step
            if a_db<=1.0 and grow<=5.0 and longer==0.0: continue
            l['amp'][k]*=10**(-a_db/20); l['decay'][k]+=grow/8.686
            if longer>0: l['decay'][k]=max(l['decay'][k]-longer/8.686,0.5*D0[i][k],0.3)
            cut+=1
        tot.append(cut)
    print('pass',it+1,'tones cut per layer',tot,flush=True)
m['articulations']['head']['layers']=json.loads(json.dumps(m['layers']))
m['fix']=m.get('fix','')+f' + high head tones checked against the recording, cut where they ring louder (tools/hf_prune2.py, above {FCUT:g} Hz)'
json.dump(m,open(dst,'w')); print('written',dst)
