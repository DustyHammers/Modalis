"""Prototype of the real-time modal drum engine (block-based, per-drum resonator bank).
One bank per drum: re-strikes add into the existing mode states (a struck membrane is linear
superposition) so polyphony per drum is free. Tension-modulation glide is driven by the bank's own
(f^2-weighted) energy, so it scales with velocity and accumulates in rolls."""
import json, numpy as np
from scipy.signal import butter, sosfilt
SR=44100; BLK=32
class ModalDrum:
    def __init__(self, path, tune_semi=0.0, decay=1.0, glide_amt=1.0, click_mix=1.0, noise_mix=1.0, use_click=True, vel_range_db=30.0, glide_w_exp=2.0):
        m=json.load(open(path)); self.m=m
        L=m['layers']; self.nl=len(L)
        self.LF=np.array([l['freq'] for l in L]); self.LD=np.array([l['decay'] for l in L])
        self.F=self.LF[0].copy(); self.D=self.LD[0].copy(); self.tau=m.get('glide_tau',0.05); self.gam=0.0
        self.A=np.array([l['amp'] for l in L]); self.P=np.array([l['phase'] for l in L])
        self.G=np.array([l['glide_g'] for l in L]); self.T=np.array([l.get('glide_tau',m.get('glide_tau',0.05)) for l in L])
        self.clicks=[np.array(l['click']) for l in L]
        nb=L[0]['noise']; self.bands=[(b['lo'],b['hi']) for b in nb]
        self.NPk=np.array([[b['peak_rms'] for b in l['noise']] for l in L])
        self.NDk=np.array([[b['decay'] for b in l['noise']] for l in L])
        self.sos=[butter(2,[lo,min(hi,21000)],'band',fs=SR,output='sos') for lo,hi in self.bands]
        _r=np.random.default_rng(0).standard_normal(1<<16)
        self.bnorm=np.array([1/np.sqrt(np.mean(sosfilt(s_,_r)[2000:]**2)) for s_ in self.sos])
        self.tune=2**(tune_semi/12); self.gamt=glide_amt
        # Decay: ring-time multiplier (0.25..4, 1 = as sampled). Low modes get the full factor, highs less
        # (w: 1 up to 2x the main mode, -0.35 per octave above, floor 0.3) so long settings don't go metallic.
        _E=self.A[-1]**2/np.maximum(self.LD[-1],.5); self.fref=2*min(self.LF[-1][np.argmax(_E)],400.0)
        self.bandfc=np.array([np.sqrt(lo*hi) for lo,hi in self.bands])
        self.set_decay(decay)
        self.cmix=click_mix; self.nmix=noise_mix; self.use_click=use_click; self.vrange=vel_range_db
        # glide calibration: hardest layer at full velocity defines reference energy
        self.Gs=self.G; self.gmax=1.3*self.G[0]+1e-6
        self.z=np.zeros(len(self.F),complex); self.env=np.zeros(len(self.bands)); self.nd=self.NDk[-1].copy()
        self.zi=[np.zeros((2,2)) for _ in self.bands]; self.rng=np.random.default_rng(7)
        self.pending=[]   # click sample playback queue: (array, pos)
    def _w(self,f): return np.clip(1-0.35*np.log2(np.maximum(f,1)/self.fref),0.3,1.0)
    def set_decay(self,decay):
        """live-adjustable: takes effect on ringing modes at the next 32-sample block"""
        self.decay=float(np.clip(decay,0.25,4.0))
    def _dmul(self,f): return self.decay**(-self._w(f))   # multiplies decay *rates*
    def _interp(self,vel):
        pos=(1-vel)*(self.nl-1); i=int(np.floor(pos)); i2=min(i+1,self.nl-1); fr=pos-i
        return i,i2,fr
    def strike(self,vel):
        vel=float(np.clip(vel,0.0,1.0)); i,i2,fr=self._interp(vel)
        gain=10**(-self.vrange*(1-vel)**1.3/20)
        amp=np.exp((1-fr)*np.log(self.A[i]+1e-9)+fr*np.log(self.A[i2]+1e-9))
        ph=self.P[i] if fr<0.5 else self.P[i2]
        self.z+=gain*amp*np.exp(1j*ph)
        self.F=(1-fr)*self.LF[i]+fr*self.LF[i2]; self.D=(1-fr)*self.LD[i]+fr*self.LD[i2]
        gt=((1-fr)*self.Gs[i]+fr*self.Gs[i2])*self.gamt; self.tau=(1-fr)*self.T[i]+fr*self.T[i2]
        # glide accumulates on re-strikes (roll), capped; scaled by how loud this hit is vs a full hit
        self.gam=min(self.gam+gt, self.gmax*self.gamt) if gt>0 else self.gam
        npk=np.exp((1-fr)*np.log(self.NPk[i]+1e-12)+fr*np.log(self.NPk[i2]+1e-12))
        self.env+=gain*npk*self.nmix; self.nd=(1-fr)*self.NDk[i]+fr*self.NDk[i2]
        if self.use_click and self.cmix>0:
            c=(1-fr)*self.clicks[i]+fr*self.clicks[i2]; self.pending.append([gain*self.cmix*c,0])
    def render(self,n):
        out=np.zeros(n); k=0
        while k<n:
            b=min(BLK,n-k)
            gam=self.gam; self.gam*=np.exp(-b/(self.tau*SR))
            p=np.exp((-self.D*self._dmul(self.F)+2j*np.pi*self.F*self.tune*(1+gam))/SR)
            pw=p[:,None]**np.arange(1,b+1)[None,:]
            zb=self.z[:,None]*pw
            out[k:k+b]=np.real(zb).sum(0)
            self.z=zb[:,-1]
            k+=b
        # noise bands (envelope per band, exp decay)
        t=np.arange(n); bmul=self._dmul(self.bandfc)
        for j,sos in enumerate(self.sos):
            if self.env[j]<1e-7: continue
            e=self.env[j]*np.exp(-self.nd[j]*bmul[j]*t/SR)
            nz,self.zi[j]=sosfilt(sos,self.rng.standard_normal(n),zi=self.zi[j])
            out+=nz*e*self.bnorm[j]
            self.env[j]=e[-1]*np.exp(-self.nd[j]*bmul[j]/SR)
        for c in self.pending:
            arr,pos=c; m_=min(n,len(arr)-pos); out[:m_]+=arr[pos:pos+m_]; c[1]+=m_
        self.pending=[c for c in self.pending if c[1]<len(c[0])]
        return out
def sequence(drums, events, dur, sr=SR):
    """events: list of (time_s, drum_name, vel). renders by splitting at event times."""
    N=int(dur*sr); out=np.zeros(N)
    ev=sorted(events); cur=0
    times=sorted(set([int(t*sr) for t,_,_ in ev]+[N]))
    ei=0
    for T in times:
        if T>cur:
            for d in drums.values(): out[cur:T]+=d.render(T-cur)
            cur=T
        while ei<len(ev) and int(ev[ei][0]*sr)==T:
            drums[ev[ei][1]].strike(ev[ei][2]); ei+=1
    return out
