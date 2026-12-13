import sys,json,numpy as np,glob; sys.path.insert(0,'/home/claude/work')
from tr_eval import ev
kit=['KICK_705_SPkick2_DRY7S','KICK_707_SPkick2_DRY7S']+[f'TOM_7{n}' for n in range(29,40)]+['SNRE_720_SPsnare1_shared','SNRE_722_SPsnare2_shared','SNRE_724_SPsnare3_shared','SNRE_725_SPsnare4_shared']
for k in sys.argv[1:] or kit:
    p=sorted(glob.glob(f'models/{k}*.json')); p=[q for q in p if 'shared' in q] or p; p=p[0]; name=p.split('/')[-1][:-5]
    for art in (['head','rim'] if 'shared' in p else ['head']):
        w,rows=ev(f'models_preclick_removal_backup/{name}.json',p,art,np.round(np.linspace(0.1,1,10),2))
        d=np.array([r[1] for r in rows]); pk=np.array([r[2] for r in rows])
        print('%-26s %-4s 0-20ms band diff: median %.1f, worst %+.1f dB at v%.1f | 20-80ms worst %+.1f | attack peak %+.1f..%+.1f dB'%(name,art,np.median(np.abs(d[:,:5])),d[:,:5].flat[np.argmax(np.abs(d[:,:5]))],rows[int(np.argmax(np.abs(d[:,:5]).max(1)))][0],d[:,5:].flat[np.argmax(np.abs(d[:,5:]))],pk.min(),pk.max()),flush=True)
