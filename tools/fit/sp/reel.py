import sys, json, glob, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
from modal import onset
drums=[l.strip() for l in open('drums.txt')]
order=sorted(drums,key=lambda d:(['KICK','SNRE','TOM'].index(d.split('_')[0]),d))
gap=np.zeros(int(0.18*SR)); big=np.zeros(int(0.6*SR)); seq=[]; log=[]
def render(drum,v,use_click):
    d=ModalDrum(f'models/{drum}.json',use_click=use_click,vel_range_db=0.0)
    d.strike(1-(v-1)/6); return d.render(int(1.6*SR))
for drum in order:
    for v in (1,7):
        x,_=sf.read(f'wav/{drum}_v{v}.wav'); t0=onset(x); x=x[t0:t0+int(1.6*SR)]
        yb=render(drum,v,True); ya=render(drum,v,False)
        ref=np.sqrt(np.mean(x[:int(.3*SR)]**2))
        def lev(y): return y*ref/np.sqrt(np.mean(y[:int(.3*SR)]**2)+1e-12)
        yb,ya=lev(yb),lev(ya)
        fo=np.r_[np.ones(len(x)-2205),np.linspace(1,0,2205)] if len(x)>2205 else 1
        seq+=[x,gap,yb[:len(x)]*fo,gap,ya[:len(x)]*fo,big]
        log.append(f'{drum} v{v}')
y=np.concatenate(seq); y*=0.89/np.max(np.abs(y))
sf.write('out/02_AB_original_vs_modal+click_vs_modal-only.wav',y.astype(np.float32),SR,subtype='PCM_24')
print(len(y)/SR,'s'); print('\n'.join(log))
