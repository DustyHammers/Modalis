import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
from modal import onset
d='TOM_735_SPgongtom1_DRY7S'
gap=np.zeros(int(0.35*SR)); big=np.zeros(int(0.9*SR)); seq=[]; lines=[]; t=0
def eng(path,v,dur,**k):
    m=ModalDrum(path,vel_range_db=0,**k); m.strike(1-(v-1)/6); y=m.render(int(dur*SR)); f=int(.2*SR); y[-f:]*=np.linspace(1,0,f); return y
def add(label,clips):
    global t
    lines.append(f'{t:7.2f}s  {label}')
    for c in clips: seq.extend([c,gap]); t+=(len(c)+len(gap))/SR
    seq.append(big); t+=len(big)/SR
for v in (1,4,7):
    x,_=sf.read(f'wav/{d}_v{v}.wav'); x=x[onset(x):]; ref=np.sqrt(np.mean(x[:int(.3*SR)]**2)); dur=len(x)/SR+0.4
    lv=lambda y: y*ref/np.sqrt(np.mean(y[:int(.3*SR)]**2))
    add(f'gong v{v}: ORIGINAL -> last fix (single-stage glide) -> NEW (two-stage glide + overtone decays)',[x,lv(eng(f'tmp_prev/{d}.json',v,dur)),lv(eng(f'models/{d}.json',v,dur))])
add('NEW gong, strike position 0 / 0.35 / 0.6 / 0.85 (vel 0.83)',[0.5*eng(f'models/{d}.json',2,4.5,strike_pos=r) for r in (0,0.35,0.6,0.85)])
add('NEW gong, Decay 0.5 / 1 / 2',[0.5*eng(f'models/{d}.json',2,dd*4+1.5,decay=dd) for dd in (0.5,1.0,2.0)])
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/12_gong_two_stage_glide.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/12_gong_two_stage_glide.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s')
