import sys,json,numpy as np,soundfile as sf
sys.path.insert(0,'/home/claude/work/tomredo/fit')
from modal import SR
def spec(s,a,b):
    s=s[int(a*SR):int(b*SR)]*np.hanning(int(b*SR)-int(a*SR)); N=1<<20; return np.fft.rfftfreq(N,1/SR),np.abs(np.fft.rfft(s,N))
for d in sys.argv[1:]:
    for v in (1,2):
        m=json.load(open(f'models/{d}.json')); l=m['layers'][v-1]; x,_=sf.read(f'wav/{d}_v{v}.wav'); t0=json.load(open(f'ana/{d}_v{v}.json'))['t0']; x=x[t0:]
        g,tau=l['glide_g'],l['glide_tau']; F=np.array(l['freq']); A=np.array(l['amp']); D=np.array(l['decay'])
        f0=F[np.argmax(np.where(F<600,A**2/np.maximum(D,.3),0))]
        a1,b1=0.010,0.060; a2,b2=0.5,1.2
        ge=g*np.mean(np.exp(-np.linspace(a1,b1,50)/tau)); gl=g*np.mean(np.exp(-np.linspace(a2,b2,50)/tau))
        f,S1=spec(x,a1,b1); _,S2=spec(x,a2,b2)
        E=np.where((F>f0*0.9)&(F<f0*5),A**2/np.maximum(D,0.3)*np.exp(-D*0.5),0); cand=[k for k in np.argsort(-E) if E[k]>0][:10]
        out=[]
        for k in sorted(cand,key=lambda k:F[k]):
            fk=F[k]; w2=(f>fk*0.985)&(f<fk*1.015); fl=f[w2][np.argmax(S2[w2])]     # late: near the slot
            w1=(f>fl*(1-0.01))&(f<fl*(1+(ge-gl)*1.3+0.01)); fe=f[w1][np.argmax(S1[w1])]   # early: between no glide and 1.3x full glide
            out.append('%.2fx:%.2f'%(fl/f0,(fe/fl-1)/(ge-gl)))
        print(d,'v%d g %.2f |'%(v,g),' '.join(out),flush=True)
