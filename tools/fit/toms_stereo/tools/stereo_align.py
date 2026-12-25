"""Tom redo experiment (2026-12-20): stereo toms with a fixed image. stereo_fit.py fitted each layer's L and R
independently, so a mode's place between the speakers moved with velocity (Kris: the 10"'s soft hits sit left, then
move to the centre). Here each mode has ONE stereo pattern for all layers: per slot, the layers' (L, R) complex
amplitudes are reduced to their best rank-1 fit, a fixed unit vector u = (uL, uR) (level and phase relation between
the channels) times a per-layer complex amplitude. Each noise band likewise gets one L/R balance for all layers.
Reads models_L/ and models_R/, writes models_L2/ and models_R2/ (same file names)."""
import sys, os, json, numpy as np
def run(drum):
    mL=json.load(open(f'models_L/{drum}.json')); mR=json.load(open(f'models_R/{drum}.json')); nl=len(mL['layers'])
    K=len(mL['layers'][0]['amp'])
    CL=np.array([np.array(l['amp'])*np.exp(1j*np.array(l['phase'])) for l in mL['layers']])
    CR=np.array([np.array(l['amp'])*np.exp(1j*np.array(l['phase'])) for l in mR['layers']])
    NL=[];NR=[]; spread=[]
    for k in range(K):
        X=np.c_[CL[:,k],CR[:,k]]
        if not np.any(np.abs(X)>0): NL.append(CL[:,k]); NR.append(CR[:,k]); continue
        U,S,Vh=np.linalg.svd(X,full_matrices=False); u=Vh[0].conj()          # X ~ s u^T with s = X u*
        s=X@u.conj(); NL.append(s*u[0]); NR.append(s*u[1])
        spread.append(S[1]**2/max((S**2).sum(),1e-30)*(np.abs(X)**2).sum())
    NL=np.array(NL).T; NR=np.array(NR).T
    kept=1-np.sum(spread)/max((np.abs(CL)**2+np.abs(CR)**2).sum(),1e-30)
    for i in range(nl):
        for m_,C in ((mL,NL),(mR,NR)):
            m_['layers'][i]['amp']=np.abs(C[i]).tolist(); m_['layers'][i]['phase']=np.angle(C[i]).tolist()
    # the noise layer: one L/R balance per band
    nb=min(len(mL['layers'][i]['noise']) for i in range(nl)); nb=min(nb,min(len(mR['layers'][i]['noise']) for i in range(nl)))
    for b in range(nb):
        v=np.array([[mL['layers'][i]['noise'][b]['peak_rms'],mR['layers'][i]['noise'][b]['peak_rms']] for i in range(nl)])
        tot=np.linalg.norm(v,axis=1); d=np.mean(v/np.maximum(tot[:,None],1e-30),axis=0); d/=np.linalg.norm(d)
        for i in range(nl):
            mL['layers'][i]['noise'][b]['peak_rms']=float(tot[i]*d[0]); mR['layers'][i]['noise'][b]['peak_rms']=float(tot[i]*d[1])
    for ch,m_ in (('L',mL),('R',mR)):
        os.makedirs(f'models_{ch}2',exist_ok=True); m_['fix']=m_.get('fix','')+' + one stereo pattern per mode (tools/stereo_align.py)'
        json.dump(m_,open(f'models_{ch}2/{drum}.json','w'))
    # the image per layer: the L/R level balance (dB) of the modes' energy
    bal=[10*np.log10((np.abs(NL[i])**2).sum()/(np.abs(NR[i])**2).sum()) for i in range(nl)]
    bal0=[10*np.log10((np.abs(CL[i])**2).sum()/(np.abs(CR[i])**2).sum()) for i in range(nl)]
    print(drum,'energy kept by one pattern per mode %.1f%%; L/R balance per layer before'%(100*kept),' '.join('%+.1f'%q for q in bal0),'after',' '.join('%+.1f'%q for q in bal))
if __name__=='__main__':
    for d in sys.argv[1:]: run(d)
