import sys, numpy as np, shutil; sys.path.insert(0,'.')
from engine import ModalDrum, SR
from scipy.signal import butter, sosfiltfilt
hp=butter(3,1500,'high',fs=SR,output='sos')
for d in sys.argv[1:]:
    for tag,p in (('old',f'models_oct_v2_backup/{d}.json'),('new',f'models/{d}.json')):
        shutil.copy(p,f'/tmp/{d}.json'); pk=[];hf=[];body=[]
        for v in np.linspace(0.02,1,50):
            m=ModalDrum(f'/tmp/{d}.json',vel_range_db=0); m.strike(float(v)); y=m.render(int(0.4*SR))
            pk.append(20*np.log10(np.abs(y[:int(.02*SR)]).max())); hf.append(10*np.log10(np.mean(sosfiltfilt(hp,y)[:int(.02*SR)]**2)))
            body.append(10*np.log10(np.mean(y[int(.05*SR):int(.3*SR)]**2)))
        pk,hf,body=map(np.array,(pk,hf,body))
        print(f'{d[:20]} {tag}: peak dB range {pk.min():.1f}..{pk.max():.1f}  max step {np.abs(np.diff(pk)).max():.1f} | HF0-20ms max step {np.abs(np.diff(hf)).max():.1f} | body/peak min..max {np.min(body-pk):.1f}..{np.max(body-pk):.1f}')
