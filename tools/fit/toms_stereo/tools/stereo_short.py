"""Stereo toms: the short slots re-solved by shortfix.py on the mono model, split into L and R with each slot's fixed
stereo pattern (stereo_align.py), so the stereo image stays one per mode. Z_L = Z_mono 2 uL/(uL+uR), Z_R likewise,
with uL/uR the slot's L/R ratio (the same in every layer after stereo_align). Usage: stereo_short.py drums..."""
import sys, json, numpy as np
for d in sys.argv[1:]:
    M=json.load(open(f'models/{d}.json')); L=json.load(open(f'models_L2/{d}.json')); R=json.load(open(f'models_R2/{d}.json')); nl=len(M['layers'])
    ZL=np.array([np.array(l['amp'])*np.exp(1j*np.array(l['phase'])) for l in L['layers']]); ZR=np.array([np.array(l['amp'])*np.exp(1j*np.array(l['phase'])) for l in R['layers']])
    ZM=np.array([np.array(l['amp'])*np.exp(1j*np.array(l['phase'])) for l in M['layers']]); D=np.array([l['decay'] for l in M['layers']])
    w=np.sum(np.abs(ZL)**2+np.abs(ZR)**2,axis=0); k_=np.argmax(np.abs(ZL)+np.abs(ZR),axis=0)
    rho=np.array([ZL[k_[k],k]/ZR[k_[k],k] if abs(ZR[k_[k],k])>0 else 1.0 for k in range(ZL.shape[1])])   # uL/uR per slot
    cL=2*rho/(rho+1); cR=2/(rho+1); n=0
    for i in range(nl):
        S=np.where((6.91/np.maximum(D[i],1e-9)<0.3)&(np.abs(ZM[i])>0))[0]; n=max(n,len(S))
        ZL[i,S]=ZM[i,S]*cL[S]; ZR[i,S]=ZM[i,S]*cR[S]
        L['layers'][i]['amp']=np.abs(ZL[i]).tolist(); L['layers'][i]['phase']=np.angle(ZL[i]).tolist()
        R['layers'][i]['amp']=np.abs(ZR[i]).tolist(); R['layers'][i]['phase']=np.angle(ZR[i]).tolist()
    json.dump(L,open(f'models_L2/{d}.json','w')); json.dump(R,open(f'models_R2/{d}.json','w')); print(d,'short slots split L/R by their fixed pattern (up to %d per layer)'%n)
