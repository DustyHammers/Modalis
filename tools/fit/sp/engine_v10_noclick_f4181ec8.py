"""Prototype of the real-time modal drum engine (block-based, per-drum resonator bank).
One bank per drum: re-strikes add into the existing mode states (a struck membrane is linear
superposition) so polyphony per drum is free. Tension-modulation glide is driven by the bank's own
(f^2-weighted) energy, so it scales with velocity and accumulates in rolls."""
import json, os, numpy as np
from scipy.signal import butter, sosfilt
from scipy.special import jn, jn_zeros
SR=44100; BLK=32
# fixed one-third-octave bands of the modelled contact noise burst (180 Hz up)
BURST_BANDS=[(180*2**(k/3),180*2**((k+1)/3)) for k in range(24) if 180*2**(k/3)<19000]
# Native sizes from the 1996 TAMA catalog (Simon Phillips Starclassic Maple kit). Best-effort reading of a low-res scan.
NATIVE_IN={'KICK':22.0,'SNRE':14.0,'TOM_729':10.0,'TOM_730':12.0,'TOM_731':13.0,'TOM_732':14.0,'TOM_733':16.0,'TOM_734':18.0,
           'TOM_735':22.0,'TOM_736':6.0,'TOM_737':6.0,'TOM_738':6.0,'TOM_739':6.0}
OCTOBANS=('TOM_736','TOM_737','TOM_738','TOM_739')
NATIVE_STRIKE=0.35   # assumed strike radius (fraction of head radius) of the original recordings - not measured
# Parameter table. 'exposed' is left undecided (None): which ones reach the plugin UI is Kris's call.
PARAMS={
 'tune_semi':   dict(default=0.0, lo=-12, hi=12,  unit='semitones', when='live',   exposed=None, doc='head tension: scales every mode'),
 'decay':       dict(default=1.0, lo=0.25,hi=4,   unit='x ring time',when='live', exposed=None, doc='ring-time multiplier with built-in HF tilt'),
 'glide_amt':   dict(default=1.0, lo=0, hi=3,     unit='x',         when='strike', exposed=None, doc='tension-modulation pitch drop depth'),
 'click_mix':   dict(default=1.0, lo=0, hi=2,     unit='x',         when='strike', exposed=None, doc='20 ms contact transient level'),
 'noise_mix':   dict(default=1.0, lo=0, hi=2,     unit='x',         when='strike', exposed=None, doc='noise layer (wires / dense modes) level'),
 'vel_range_db':dict(default=30.0,lo=0, hi=48,    unit='dB',        when='strike', exposed=None, doc='level span from vel 0 to vel 1'),
 'strike_pos':  dict(default=NATIVE_STRIKE, lo=0.0, hi=0.95, unit='r/a', when='strike', exposed=None, doc='0 = centre, 1 = rim; reshapes modes by membrane mode shape J_m(j_mn r). Not on bass drums (fixed beater position, as sampled)'),
 'size_in':     dict(default=None, lo=None, hi=None, unit='inch',   when='live',   exposed=None, doc='head diameter: f ~ 1/D, decay rates ~ 1/D (constant Q), noise bands shift; default = catalog size, range 0.5x..2x'),
 'tube_len':    dict(default=1.0, lo=0.5, hi=2.0, unit='x length',  when='live',   exposed=None, doc='octobans only: scales the air-column (main pitch) modes ~ 1/length'),
}
class ModalDrum:
    def __init__(self, path, tune_semi=0.0, decay=1.0, glide_amt=1.0, click_mix=1.0, noise_mix=1.0, use_click=True, vel_range_db=30.0, glide_w_exp=2.0,
                 strike_pos=None, size_in=None, tube_len=1.0):
        m=json.load(open(path)); self.m=m
        name=os.path.basename(path); self.key=next((k for k in NATIVE_IN if name.startswith(k)),None)
        self.arts=m.get('articulations'); self.art='head'
        L=m['layers'] if not self.arts else self.arts['head']['layers']; self.nl=len(L)
        self.LF=np.array([l['freq'] for l in L]); self.LD=np.array([l['decay'] for l in L])
        self.F=self.LF[0].copy(); self.D=self.LD[0].copy(); self.tau=m.get('glide_tau',0.05); self.gam=0.0
        self.A=np.array([l['amp'] for l in L]); self.P=np.array([l['phase'] for l in L])
        self.G=np.array([l['glide_g'] for l in L]); self.T=np.array([l.get('glide_tau',m.get('glide_tau',0.05)) for l in L])
        self.GW=np.array([l['glide_w'] for l in L]) if 'glide_w' in L[0] else None; self.gw=None
        self.G2=np.array([l.get('glide_g2',0.0) for l in L]); self.T2=np.array([l.get('glide_tau2',1.0) for l in L]); self.gam2=0.0; self.tau2=1.0
        self.TR=[l.get('transient') for l in L]   # modelled contact transient per layer (no recorded audio)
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
        if self.arts: self._art_tables={a:self._tables(v['layers']) for a,v in self.arts.items()}
        self.click_gain={a:float(v.get('click_gain',0.0)) for a,v in self.arts.items()} if self.arts else {}
        self.transients=[]   # modelled contact clicks (short HF modes), rendered outside the main bank
        self.z=np.zeros(len(self.F),complex); self.env=np.zeros(len(self.bands)); self.nd=self.NDk[-1].copy()
        self.zi=[np.zeros((2,2)) for _ in self.bands]; self.rng=np.random.default_rng(7)
        self.pulses=[]    # modelled contact pulses: [t0_s, width_s, amp, pos]
        self.bursts=[]    # modelled contact noise bursts: [pk(nb), tp(nb), d(nb), pos]
        self.bsos=[butter(2,[lo,min(hi,20000)],'band',fs=SR,output='sos') for lo,hi in BURST_BANDS]
        _rb=np.random.default_rng(0).standard_normal(1<<16)
        self.bbnorm=np.array([1/np.sqrt(np.mean(sosfilt(s_,_rb)[2000:]**2)) for s_ in self.bsos])
        self.bzi=[np.zeros((2,2)) for _ in BURST_BANDS]; self.brng=np.random.default_rng(11)
        self._label_modes()
        self.D0=NATIVE_IN.get(self.key,14.0); self.is_octoban=self.key in OCTOBANS
        self.is_kick=(self.key=='KICK')     # bass drums: fixed beater position (as sampled), no strike_pos
        self.r0=NATIVE_STRIKE; self.strike_pos=self.r0 if (strike_pos is None or self.is_kick) else float(np.clip(strike_pos,0,0.95))
        self.sf=1.0; self.size_in=self.D0
        if size_in is not None: self.set_size(size_in)
        self.tubefac=np.ones(len(self.F)); self.tube_len=1.0; self.set_tube_len(tube_len)
    # ---------------- mode shapes / strike position ----------------
    def _label_modes(self):
        """Strike-position model.
        - main-mode cluster (<=1.10x main): softened physical drop toward the rim (sqrt of J0 ratio, max -6 dB);
          total modal energy is renormalised so position changes timbre, not level
        - low modes (1.10x .. 3.6x main): nearest ideal circular-membrane mode (m,n), shape J_m(j_mn r)
        - dense region (>3.6x main): mode identity is meaningless, use the RMS shape of all membrane modes within +-8 %
          of that frequency ratio (a smooth 'brightness vs radius' curve)"""
        mid=self.nl//2; F=self.LF[mid]; E=self.A[mid]**2/np.maximum(self.LD[mid],.5)
        low=F<600; self.f_main=F[low][np.argmax(E[low])] if low.any() else F[np.argmax(E)]
        tab=sorted(((mm,n,jn_zeros(mm,10)[n-1]) for mm in range(0,40) for n in range(1,11)),key=lambda t:t[2])
        j01=tab[0][2]; self._tab_m=np.array([t[0] for t in tab]); self._tab_j=np.array([t[2] for t in tab]); rat=self._tab_j/j01
        self.mode_kind=np.zeros(len(F),int)          # 0 main, 1 labelled low mode, 2 dense
        self.mode_m=np.zeros(len(F),int); self.mode_j=np.zeros(len(F)); self.dense_idx=[None]*len(F)
        for k,f in enumerate(F):
            r=f/self.f_main
            if r<1.10: self.mode_kind[k]=0
            elif r<3.6:
                i=int(np.argmin(np.abs(np.log(rat[1:]/r))))+1
                self.mode_kind[k]=1; self.mode_m[k]=tab[i][0]; self.mode_j[k]=tab[i][2]
            else:
                self.mode_kind[k]=2; self.dense_idx[k]=np.where(np.abs(np.log(rat/r))<np.log(1.08))[0]
    def _strike_gain(self):
        if self.is_kick or self.strike_pos==self.r0: return 1.0
        r,r0=self.strike_pos,self.r0; g=np.ones(len(self.mode_kind))
        lo=self.mode_kind==1
        p0=jn(self.mode_m[lo],self.mode_j[lo]*r0); p=jn(self.mode_m[lo],self.mode_j[lo]*r); eps=0.15*np.where(p0>=0,1.0,-1.0)
        g[lo]=np.clip((p+eps)/(p0+eps),-2.0,2.0)
        # main mode: physical drop toward the rim, but softened (square root of the ideal J0 ratio, floor -6 dB)
        mm=self.mode_kind==0; j=2.4048
        g[mm]=np.clip(np.sqrt(max(jn(0,j*r),0.0)/jn(0,j*r0)),0.5,1.25)
        for k in np.where(self.mode_kind==2)[0]:
            ix=self.dense_idx[k]
            if ix is None or len(ix)==0: continue
            a=np.sqrt(np.mean(jn(self._tab_m[ix],self._tab_j[ix]*r)**2)); b=np.sqrt(np.mean(jn(self._tab_m[ix],self._tab_j[ix]*r0)**2))
            g[k]=np.clip((a+0.02)/(b+0.02),0.5,2.0)
        # keep the hit's total modal energy equal to the as-sampled strike, so position changes timbre, not level
        mid=self.nl//2; e=self.A[mid]**2/np.maximum(self.LD[mid],.5)
        # keep the main-mode cluster at least 6 dB above any other single slot's sustained energy (A^2/2d),
        # so a rim strike can brighten the drum but never hand the pitch to an overtone
        if mm.any() and (~mm).any():
            A=self.A[mid]; D=self.LD[mid]
            # check amplitudes over the main mode's whole ring (up to its T60): main must stay >= 2x any other slot
            tt=np.linspace(0,6.91/np.median(D[mm]),24)[:,None]
            def margin(gg):
                am=np.abs(np.sum((A[mm]*gg[mm])[None,:]*np.exp(-D[mm][None,:]*tt),1))
                ao=np.max(np.abs(A[~mm]*gg[~mm])[None,:]*np.exp(-D[~mm][None,:]*tt),1)
                return np.min(am/(2.0*np.maximum(ao,1e-12)))
            # relative rule: a strike position may not bring any overtone closer to the main mode than the
            # as-sampled hit already does (and never closer than 6 dB if the as-sampled hit is clear of that)
            lim=min(margin(np.ones_like(g)),1.0); k=margin(g)
            if k<lim: g[~mm]*=k/lim
        return g*np.sqrt(e.sum()/np.sum(e*g**2))
    # ---------------- size / tube ----------------
    def set_size(self,size_in):
        d=float(np.clip(size_in,0.5*self.D0,2.0*self.D0)); self.size_in=d; self.sf=self.D0/d
        edges=[(lo*self.sf,min(hi*self.sf,21000)) for lo,hi in self.bands]
        self.sos=[butter(2,[max(lo,20),max(hi,lo*1.05+1)],'band',fs=SR,output='sos') for lo,hi in edges]
        _r=np.random.default_rng(0).standard_normal(1<<16)
        self.bnorm=np.array([1/np.sqrt(np.mean(sosfilt(s_,_r)[2000:]**2)) for s_ in self.sos])
    def set_tube_len(self,x):
        self.tube_len=float(np.clip(x,0.5,2.0))
        if self.is_octoban:
            cl=np.abs(np.log(self.LF[self.nl//2]/self.f_main))<np.log(1.10)
            self.tubefac=np.where(cl,1.0/self.tube_len,1.0)
    def set(self,name,val):
        if name=='tune_semi': self.tune=2**(val/12)
        elif name=='decay': self.set_decay(val)
        elif name=='glide_amt': self.gamt=val
        elif name=='click_mix': self.cmix=val
        elif name=='noise_mix': self.nmix=val
        elif name=='vel_range_db': self.vrange=val
        elif name=='strike_pos':
            if not self.is_kick: self.strike_pos=float(np.clip(val,0,0.95))
        elif name=='size_in': self.set_size(val)
        elif name=='tube_len': self.set_tube_len(val)
        else: raise KeyError(name)
    def _tables(self,L):
        """per-articulation layer tables (same shapes as the single-articulation fields)"""
        return dict(nl=len(L),LF=np.array([l['freq'] for l in L]),LD=np.array([l['decay'] for l in L]),
            A=np.array([l['amp'] for l in L]),P=np.array([l['phase'] for l in L]),G=np.array([l['glide_g'] for l in L]),
            T=np.array([l.get('glide_tau',0.05) for l in L]),G2=np.array([l.get('glide_g2',0.0) for l in L]),
            T2=np.array([l.get('glide_tau2',1.0) for l in L]),GW=(np.array([l['glide_w'] for l in L]) if 'glide_w' in L[0] else None),
            TR=[l.get('transient') for l in L],NPk=np.array([[b['peak_rms'] for b in l['noise']] for l in L]),
            NDk=np.array([[b['decay'] for b in l['noise']] for l in L]),
            CM=[np.array(l['click_modes']) if 'click_modes' in l else None for l in L])
    def _use_art(self,art):
        if not self.arts or art==self.art: return
        t=self._art_tables[art]; self.art=art
        self.nl=t['nl']; self.LF=t['LF']; self.LD=t['LD']; self.A=t['A']; self.P=t['P']; self.G=t['G']; self.Gs=t['G']
        self.T=t['T']; self.G2=t['G2']; self.T2=t['T2']; self.GW=t['GW']; self.TR=t['TR']; self.NPk=t['NPk']; self.NDk=t['NDk']
    def _w(self,f): return np.clip(1-0.35*np.log2(np.maximum(f,1)/self.fref),0.3,1.0)
    def set_decay(self,decay):
        """live-adjustable: takes effect on ringing modes at the next 32-sample block"""
        self.decay=float(np.clip(decay,0.25,4.0))
    def _dmul(self,f): return self.decay**(-self._w(f))   # multiplies decay *rates*
    def _interp(self,vel):
        pos=(1-vel)*(self.nl-1); i=int(np.floor(pos)); i2=min(i+1,self.nl-1); fr=pos-i
        return i,i2,fr
    def strike(self,vel,art='head'):
        self._use_art(art)
        vel=float(np.clip(vel,0.0,1.0)); i,i2,fr=self._interp(vel)
        gain=10**(-self.vrange*(1-vel)**1.3/20)
        amp=np.exp((1-fr)*np.log(self.A[i]+1e-9)+fr*np.log(self.A[i2]+1e-9))
        ph=self.P[i] if fr<0.5 else self.P[i2]
        self.z+=gain*amp*self._strike_gain()*np.exp(1j*ph)
        self.F=(1-fr)*self.LF[i]+fr*self.LF[i2]; self.D=(1-fr)*self.LD[i]+fr*self.LD[i2]
        if self.GW is not None: self.gw=(1-fr)*self.GW[i]+fr*self.GW[i2]
        gt=((1-fr)*self.Gs[i]+fr*self.Gs[i2])*self.gamt; self.tau=(1-fr)*self.T[i]+fr*self.T[i2]
        # glide accumulates on re-strikes (roll), capped; scaled by how loud this hit is vs a full hit
        self.gam=min(self.gam+gt, self.gmax*self.gamt) if gt>0 else self.gam
        # slow second glide stage (gong drum): same accumulate-and-cap logic
        gt2=((1-fr)*self.G2[i]+fr*self.G2[i2])*self.gamt; self.tau2=(1-fr)*self.T2[i]+fr*self.T2[i2]
        if gt2>0: self.gam2=min(self.gam2+gt2, 1.3*max(self.G2[0],1e-6)*self.gamt)
        npk=np.exp((1-fr)*np.log(self.NPk[i]+1e-12)+fr*np.log(self.NPk[i2]+1e-12))
        self.env+=gain*npk*self.nmix; self.nd=(1-fr)*self.NDk[i]+fr*self.NDk[i2]
        if self.use_click and self.cmix>0:
            # modelled contact transient: damped modes + contact pulses (both layers, crossfaded) + one noise burst
            for w_,j_ in ((1-fr,i),(fr,i2)):
                tr=self.TR[j_]
                if w_<1e-6 or not tr: continue
                if tr.get('modes'): self.transients.append([np.array(tr['modes']),gain*self.cmix*w_,0])
                for t0_,wd_,a_ in tr.get('pulses',[]): self.pulses.append([t0_,wd_,gain*self.cmix*w_*a_,0])
            tri,tri2=self.TR[i],self.TR[i2]
            if tri and tri2 and tri.get('burst') and tri2.get('burst'):
                B1=np.array(tri['burst']); B2=np.array(tri2['burst'])
                pk=np.exp((1-fr)*np.log(B1[:,0]+1e-12)+fr*np.log(B2[:,0]+1e-12))
                self.bursts.append([gain*self.cmix*pk,(1-fr)*B1[:,1]+fr*B2[:,1],(1-fr)*B1[:,2]+fr*B2[:,2],0])
        # modelled rim click (hoop resonances), added on top of the sampled-residual click; 0 = as sampled
        if self.arts and self.click_gain.get(art,0)>0:
            cm=self._art_tables[art]['CM'][i if fr<0.5 else i2]
            if cm is not None: self.transients.append([cm,gain*self.click_gain[art],0])
    def render(self,n):
        out=np.zeros(n); k=0
        while k<n:
            b=min(BLK,n-k)
            gam=self.gam+self.gam2 if self.gam2 else self.gam
            self.gam*=np.exp(-b/(self.tau*SR))
            if self.gam2: self.gam2*=np.exp(-b/(self.tau2*SR))
            if self.gw is not None:
                p=np.exp((-self.D*self._dmul(self.F)*self.sf+2j*np.pi*self.F*self.tune*self.sf*self.tubefac*(1+gam*self.gw))/SR)
            elif self.sf==1.0 and self.tube_len==1.0:
                p=np.exp((-self.D*self._dmul(self.F)+2j*np.pi*self.F*self.tune*(1+gam))/SR)
            else:
                p=np.exp((-self.D*self._dmul(self.F)*self.sf+2j*np.pi*self.F*self.tune*self.sf*self.tubefac*(1+gam))/SR)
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
        for tr in self.transients:
            cm,g_,pos=tr; t=(pos+np.arange(n))/SR
            for f_,d_,a_,p_ in cm: out+=g_*a_*np.exp(-d_*t)*np.cos(2*np.pi*f_*self.tune*t+p_)
            tr[2]+=n
        self.transients=[tr for tr in self.transients if tr[2]<0.25*SR]
        for pu in self.pulses:
            # contact pulse: Ricker wavelet (zero mean) centred at tc with peak frequency fp
            tc_,fp_,a_,pos=pu; t=(pos+np.arange(n))/SR-tc_; u=(np.pi*fp_*t)**2
            out+=a_*(1-2*u)*np.exp(-u)
            pu[3]+=n
        self.pulses=[pu for pu in self.pulses if pu[3]/SR<pu[0]+3.0/pu[1]]
        if self.bursts:
            envs=np.zeros((len(BURST_BANDS),n))
            for bu in self.bursts:
                pk,tp,dd,pos=bu; t=(pos+np.arange(n))/SR
                envs+=pk[:,None]*np.where(t[None,:]<tp[:,None],t[None,:]/np.maximum(tp[:,None],1e-4),np.exp(-dd[:,None]*np.maximum(t[None,:]-tp[:,None],0)))
                bu[3]+=n
            for j,sos in enumerate(self.bsos):
                if envs[j].max()<1e-9: continue
                nz,self.bzi[j]=sosfilt(sos,self.brng.standard_normal(n),zi=self.bzi[j])
                out+=nz*envs[j]*self.bbnorm[j]
            self.bursts=[bu for bu in self.bursts if bu[3]<0.12*SR]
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
