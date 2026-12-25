import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from fix_models2 import solve_layer, t60, engine_t60
from modal import SR
for d in [l.strip() for l in open('drums.txt')]:
    if d.startswith('SNRE'): continue
    path=f'models/{d}.json'; m=json.load(open(path)); nl=len(m['layers'])
    mid=nl//2; Fm=np.array(m['layers'][mid]['freq']); E=np.array(m['layers'][mid]['amp'])**2/np.maximum(np.array(m['layers'][mid]['decay']),.5); fm=Fm[Fm<600][np.argmax(E[Fm<600])]
    for i,l in enumerate(m['layers']):
        if max(l['amp'])<=2.5: continue
        v=i+1; bk=json.load(open(f'models_v1_backup/{d}.json'))['layers'][i]
        F=np.array(bk['freq']); D=np.array(bk['decay']); A0=np.array(bk['amp']); use=A0>0
        j=json.load(open(f'ana/{d}_v{v}.json')); x,_=sf.read(f'wav/{d}_v{v}.wav'); t0=j['t0']
        target=t60(x[t0:len(x)-int(0.12*SR)],fm)
        cl=np.where(np.abs(np.log(F/fm))<np.log(1.10))[0]; keep=[]
        for c in cl[np.argsort(-A0[cl])]:
            if len(keep)<2 and all(abs(F[c]-F[k])>=3 for k in keep): keep.append(c)
            else: use[c]=False
        dd=6.91/target if np.isfinite(target) else np.median(D[keep])
        for it in range(3):
            D[keep]=dd
            A,ph,nb,click,snr=solve_layer(x,t0,l['glide_g'],l['glide_tau'],F,D,use,d)
            l.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=ph.tolist(),noise=nb,click=click.tolist(),snr=snr); json.dump(m,open(path,'w'))
            cur=engine_t60(path,v,nl,fm,len(x)+2*SR)
            if not np.isfinite(cur) or not np.isfinite(target) or 0.9<cur/target<1.1: break
            dd*=cur/target
        print(d,'v%d'%v,'maxA %.2f T60 engine %.2f orig %.2f'%(A.max(),cur,target),flush=True)
