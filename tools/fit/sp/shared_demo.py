import sys, numpy as np, soundfile as sf
sys.path.insert(0,'.'); from engine import ModalDrum, SR
P='models/SNRE_722_SPsnare2_shared.json'
seq=[]; lines=['Snare 2 SHARED model (head + rim shot on one bank), engine only, defaults, velocity range 24 dB.','']; t=0
def clip(y,f=0.08):
    n=int(f*SR); y=y.copy(); y[-n:]*=np.linspace(1,0,n); return y
def add(label,ys,pause=0.7):
    global t
    lines.append(f'{t:6.2f}s  {label}')
    for y in ys: seq.append(y); t+=len(y)/SR
    seq.append(np.zeros(int(pause*SR))); t+=pause
# 1 rim click amount ladder
for v in (1.0,0.6):
    ys=[]
    for g in (0.0,0.5,1.0,2.0):
        m=ModalDrum(P,vel_range_db=24); m.click_gain['rim']=g; m.strike(v,art='rim'); ys.append(clip(m.render(int(1.1*SR))))
    add(f'rim shot vel {v}: rim click 0 (as now) / 0.5 / 1.0 / 2.0',ys)
# 2 velocity sweep with click 1.0
ys=[]
for v in np.linspace(0.05,1,12):
    m=ModalDrum(P,vel_range_db=24); m.click_gain['rim']=1.0; m.strike(float(v),art='rim'); ys.append(clip(m.render(int(1.0*SR))))
add('rim shot velocity sweep 0.05 -> 1.0 with rim click 1.0',ys)
# 3 shared bank: the rim ring carries on under following head hits (one drum, superposed)
for g in (0.0,1.0):
    m=ModalDrum(P,vel_range_db=24); m.click_gain['rim']=g; out=[]
    bpm=100; s16=60/bpm/4
    pat=[('rim',1.0),(None,0),('head',0.3),(None,0),('head',0.75),(None,0),('head',0.3),('head',0.4),
         ('rim',0.85),(None,0),('head',0.3),(None,0),('head',0.8),('head',0.35),('rim',0.9),(None,0)]*2
    for art,v in pat:
        if art: m.strike(v,art=art)
        out.append(m.render(int(s16*SR)))
    out.append(m.render(int(1.0*SR)))
    add(f'groove on ONE shared bank (rim shots ring on under ghost/head notes), rim click {g}',[clip(np.concatenate(out),0.3)])
y=np.concatenate(seq); y*=0.89/np.abs(y).max()
sf.write('out/18_snare2_shared_rimclick.wav',y.astype(np.float32),SR,subtype='PCM_16'); open('out/18_snare2_shared_rimclick.txt','w').write('\n'.join(lines))
print('\n'.join(lines)); print(round(len(y)/SR,1),'s','nan' if np.isnan(y).any() else 'ok')
