"""Add an articulation (from a separate model) to an existing shared model: union of mode slots.
Slots whose median frequency matches an existing slot within 0.5 % are the same oscillator; the rest are appended.
Existing articulations get the new slots silent (amp 0), so they sound exactly as before."""
import sys, json, numpy as np
def merge(shared_path, src_path, art, out_path=None):
    S=json.load(open(shared_path)); R=json.load(open(src_path))
    K=len(S['articulations']['head']['layers'][0]['freq'])
    fS=np.median(np.array([l['freq'] for l in S['articulations']['head']['layers']]),0)
    fR=np.median(np.array([l['freq'] for l in R['layers']]),0); dR=np.median(np.array([l['decay'] for l in R['layers']]),0)
    pairs=sorted([(abs(fS[i]-fR[j])/fS[i],i,j) for i in range(K) for j in range(len(fR)) if abs(fS[i]-fR[j])/fS[i]<0.005])
    mS={};mR={}
    for e,i,j in pairs:
        if i not in mS and j not in mR: mS[i]=j; mR[j]=i
    new=[j for j in range(len(fR)) if j not in mR]; K2=K+len(new)
    slot={j:mR[j] for j in mR}; slot.update({j:K+k for k,j in enumerate(new)})
    def pad(l):
        for key,v in list(l.items()):
            if isinstance(v,list) and len(v)==K and key not in ('noise',):
                if key=='freq': l[key]=v+[float(fR[j]) for j in new]
                elif key=='decay': l[key]=v+[float(dR[j]) for j in new]
                elif key=='glide_w': l[key]=v+[0.0]*len(new)
                else: l[key]=v+[0.0]*len(new)
        return l
    for a in S['articulations']: S['articulations'][a]['layers']=[pad(l) for l in S['articulations'][a]['layers']]
    S['layers']=S['articulations']['head']['layers']
    fill_f=np.array(S['layers'][len(S['layers'])//2]['freq']); fill_d=np.array(S['layers'][len(S['layers'])//2]['decay'])
    out=[]
    for l in R['layers']:
        F=fill_f.copy(); D=fill_d.copy(); A=np.zeros(K2); P=np.zeros(K2)
        for src,dst in slot.items(): F[dst]=l['freq'][src]; D[dst]=l['decay'][src]; A[dst]=l['amp'][src]; P[dst]=l['phase'][src]
        L=dict(l); L.update(freq=F.tolist(),decay=D.tolist(),amp=A.tolist(),phase=P.tolist()); L.pop('glide_w',None); out.append(L)
    S['articulations'][art]={'source':R.get('drum',src_path),'layers':out}; S['K']=K2
    json.dump(S,open(out_path or shared_path,'w'))
    return K,len(mR),len(new),K2
if __name__=='__main__':
    print('bank %d, shared with existing %d, new %d -> %d'%merge(*sys.argv[1:4]))
