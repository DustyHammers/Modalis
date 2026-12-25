"""Velocity sweep through the engine (hit variation on, as the plugin): the level of the main band (fundamental's
1/3 octave) over 0.1-0.6 s and the whole hit's level, at 25 velocities; prints dips (a velocity more than 4 dB under
both neighbours' mean)."""
import sys,json,numpy as np
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from scipy.signal import butter,sosfiltfilt
for d in sys.argv[1:]:
    m=json.load(open(f'models/{d}.json')); f0=m['f0']; V=np.linspace(0.04,1,25); Lf=[];La=[]
    sos=butter(3,[f0*0.85,f0*1.18],'band',fs=SR,output='sos')
    for v in V:
        e=ModalDrum(f'models/{d}.json',vel_range_db=0); e.strike(v); y=e.render(int(0.7*SR))
        Lf.append(10*np.log10(np.mean(sosfiltfilt(sos,y)[int(0.1*SR):int(0.6*SR)]**2)+1e-20)); La.append(10*np.log10(np.mean(y**2)+1e-20))
    Lf=np.array(Lf); La=np.array(La)
    dips=[('%.2f'%V[i],round(Lf[i]-(Lf[i-1]+Lf[i+1])/2,1)) for i in range(1,len(V)-1) if Lf[i]<(Lf[i-1]+Lf[i+1])/2-4]
    print(d,'main band dB rel max:',' '.join('%.0f'%q for q in Lf-Lf.max()),'| dips:',dips or 'none',flush=True)
