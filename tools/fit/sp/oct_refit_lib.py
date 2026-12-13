import numpy as np
from modal import SR
def peaks(x,a,b,n=6,flo=70,fhi=1500):
    seg=x[int(a*SR):int(b*SR)]; S=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),1<<16)); f=np.fft.rfftfreq(1<<16,1/SR)
    S[(f<flo)|(f>fhi)]=0; out=[]; top=S.max()
    for _ in range(n):
        i=int(np.argmax(S));
        if S[i]<top*10**(-40/20): break
        out.append(f[i]); S[max(0,i-60):i+60]=0
    return out
