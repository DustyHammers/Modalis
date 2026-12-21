"""One stereo model per tom from the stereo fixed-image pair (models_L2_r5 / models_R2_r5, one image per mode):
each slot's (L, R) amplitudes over the layers are exactly rank 1, so ZL = s uL, ZR = s uR with one (uL, uR) per slot
(|uL|^2 + |uR|^2 = 2, uL + uR real and positive, so s is the mode's mono amplitude). The layers keep L's noise layer
and transient and get R's as noise_r / transient_r. Usage: make_stereo.py OUT_DIR drums..."""
import sys, json, numpy as np
out=sys.argv[1]
for d in sys.argv[2:]:
    L=json.load(open(f'/home/claude/work/tomredo/models_L2_r5/{d}.json')); R=json.load(open(f'/home/claude/work/tomredo/models_R2_r5/{d}.json')); nl=len(L['layers'])
    ZL=np.array([np.array(l['amp'])*np.exp(1j*np.array(l['phase'])) for l in L['layers']]); ZR=np.array([np.array(l['amp'])*np.exp(1j*np.array(l['phase'])) for l in R['layers']])
    K=ZL.shape[1]; uL=np.ones(K,complex); uR=np.ones(K,complex); S=np.zeros((nl,K),complex); worst=0.0
    for k in range(K):
        X=np.c_[ZL[:,k],ZR[:,k]]
        if not np.any(np.abs(X)>0): continue
        _,sv,Vh=np.linalg.svd(X,full_matrices=False); u=Vh[0]*np.sqrt(2)      # X = s u (rows), u the first right singular row
        ph=np.angle(u[0]+u[1]); u=u*np.exp(-1j*ph); uL[k],uR[k]=u
        S[:,k]=X@u.conj()/2
        worst=max(worst,np.max(np.abs(np.c_[S[:,k]*u[0],S[:,k]*u[1]]-X))/max(np.abs(X).max(),1e-30))
    m=json.loads(json.dumps(L))
    for i,(l,lr) in enumerate(zip(m['layers'],R['layers'])):
        l['amp']=np.abs(S[i]).tolist(); l['phase']=np.angle(S[i]).tolist(); l['noise_r']=lr['noise']; l['transient_r']=lr['transient']
    m['stereo']={'uL':[[float(z.real),float(z.imag)] for z in uL],'uR':[[float(z.real),float(z.imag)] for z in uR]}
    m['drum']=d; m['fix']=m.get('fix','')+' + one stereo model (tools/make_stereo.py)'
    json.dump(m,open(f'{out}/{d}.json','w')); print(d,'rank-1 reconstruction worst %.1e'%worst)
