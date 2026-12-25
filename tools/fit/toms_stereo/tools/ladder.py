"""Velocity ladders for listening: engine output only (modes + modelled noise layer; no contact transient yet),
plugin defaults (30 dB velocity range, hit variation on), 8 hits soft to hard, one file per tom, one common gain."""
import sys, json, numpy as np, soundfile as sf, subprocess
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from engine import ModalDrum, SR
names={'TOM_970_Tom10in':'Tom10in','TOM_971_Tom12in':'Tom12in','TOM_972_Tom13in':'Tom13in','TOM_973_Tom14in':'Tom14in',
       'TOM_974_Tom15in':'Tom15in','TOM_975_Floor16in':'Floor16in','TOM_976_Floor18in':'Floor18in'}
out=sys.argv[1]; GA=float(sys.argv[2]) if len(sys.argv)>2 else 1.0; SUF=sys.argv[3] if len(sys.argv)>3 else ''; vels=np.linspace(0.125,1.0,8); Y={}
for d,n in names.items():
    gap=3.5 if 'Floor' in d or '15' in d else 2.5
    e=ModalDrum(f'models/{d}.json',glide_amt=GA); y=[]
    for v in vels: e.strike(float(v)); y.append(e.render(int(gap*SR)))
    y.append(e.render(int(2.5*SR))); Y[n]=np.concatenate(y)
g=float(sys.argv[4]) if len(sys.argv)>4 else 10**(-1/20)/max(np.abs(y).max() for y in Y.values()); print('gain',g)
for n,y in Y.items():
    w=f'{out}/{n}_head_ladder{SUF}.wav'; sf.write(w,y*g,SR,subtype='PCM_16')
    subprocess.run(['ffmpeg','-y','-loglevel','error','-i',w,'-b:a','320k',w[:-4]+'.mp3'],check=True)
    print(n,'%.1f s'%(len(y)/SR))
