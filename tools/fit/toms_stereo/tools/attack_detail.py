import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
from scipy.signal import butter,sosfiltfilt
B=[(80*2**(k/3),80*2**((k+1)/3)) for k in range(23)]; W=[(0,0.005),(0.005,0.02),(0.02,0.06),(0.06,0.15)]
SOS=[butter(3,b,'band',fs=SR,output='sos') for b in B]
def lv(y): return np.array([[10*np.log10(np.mean(sosfiltfilt(s,y)[int(a*SR):int(b*SR)]**2)+1e-20) for a,b in W] for s in SOS])
mdir,wdir,d,v=sys.argv[1],sys.argv[2],sys.argv[3],int(sys.argv[4]); info=json.load(open('layers_info.json'))
pk={l['v']:l['peak_dbfs'] for l in info[d]['layers']}; vel=1-(v-1)/6; g=10**(((pk[v]-pk[1])+30*(1-vel)**1.3)/20)
x,_=sf.read(f'{wdir}/{d}_v{v}.wav'); t0=json.load(open(f'ana/{d}_v{v}.json'))['t0']; xs=g*x[t0:t0+int(0.3*SR)]
def rend(**kw):
    e=ModalDrum(f'{mdir}/{d}.json',vel_range_db=0,variation=False,**kw); e.strike(vel); return e.render(int(0.3*SR))
Lx=lv(xs); Ly=lv(rend()); Lm=lv(rend(use_click=False,noise_mix=0)); top=Lx[:,0].max()
print('band    rec(0-5/5-20/20-60/60-150)      model                      modes only')
for i,(lo,hi) in enumerate(B):
    print('%5.0f  %s | %s | %s'%(np.sqrt(lo*hi),' '.join('%5.0f'%(q-top) for q in Lx[i]),' '.join('%5.0f'%(q-top) for q in Ly[i]),' '.join('%5.0f'%(q-top) for q in Lm[i])))
print('peak rec %.2f model %.2f'%(np.abs(xs[:int(0.05*SR)]).max(),np.abs(rend()[:int(0.05*SR)]).max()))
