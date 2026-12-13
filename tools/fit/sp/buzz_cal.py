import sys,numpy as np; sys.path.insert(0,'/home/claude/work')
import engine as N
from scipy.signal import butter,sosfiltfilt
SR=44100
M={'kick':'models/KICK_705_SPkick2_DRY7S.json','t1':'models/TOM_729_SPtom1_DRY7S.json','t2':'models/TOM_730_SPtom2_DRY7S.json','t4':'models/TOM_732_SPtom4_DRY7S.json','t6':'models/TOM_734_SPtom6_DRY7S.json','gong':'models/TOM_735_SPgongtom1_DRY7S.json','oct1':'models/TOM_736_SPoctoban1_DRY7S.json','sn':'models/SNRE_722_SPsnare2_shared.json'}
def kit(b):
    return N.Kit({k:N.ModalDrum(p,variation=False,vel_range_db=24) for k,p in M.items()},snare_buzz=b)
hp=butter(3,2000,'high',fs=SR,output='sos')
def db(x): return 10*np.log10(np.mean(x**2)+1e-20)
# reference: the snare's own hit at vel 0.5, wire band (>2k) 0-300 ms
k=kit(0); ref=k.sequence([(0,'sn',0.5)],0.3); r_hf=db(sosfiltfilt(hp,ref))
for amt in (0.5,1.0):
    row=[]
    for d in ('kick','t1','t2','t4','t6','gong','oct1'):
        a=kit(0).sequence([(0,d,1.0)],0.5); b=kit(amt).sequence([(0,d,1.0)],0.5); s=b-a
        row.append('%s %+.0f/%+.0f'%(d,db(sosfiltfilt(hp,s[:int(.3*SR)]))-r_hf,db(s)-db(a)))
    print('buzz %.1f: sympathetic wires >2k re snare vel0.5 wires / sympathetic total re the hit itself (dB):'%amt,' | '.join(row))
