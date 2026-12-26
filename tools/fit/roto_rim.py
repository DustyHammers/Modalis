"""The roto-toms' rim shots (Kris, 2026-12-26, version G; renders `RotoToms_RimShots_ABC`, `_DEF`, `_FG`): the crack, at the hardest hit (the copper's stick-on-steel crack
and hoop ring, the hoop thinner and softer, s 1.2, the crack -6 dB from the copper's balance), carried to the softer
layers by the stick-on-hoop contact's physics instead of the copper's derived layers: the hit's impulse (and so the
crack's level) follows the drum's own low tones layer by layer, and the contact lasts longer on a softer hit as a Hertz
contact does (duration x speed^-1/5, speed from the engine's velocity law at 24 dB), so a soft rim shot's crack is
duller and a hard one's brighter.
The hardest hit (F): the crack (contact modes, pulses, burst) and the hoop's ring (in the rim-only slots, no new slots) from
the copper snare's wires-off rim shot (`SNRE_960_Copper14x7_off`, the stick on its steel hoop, as recorded), at the
copper's balance between crack and drum (0-20 ms, through the prototype engine), then the roto-tom's pressed
triple-flange hoop taken as thinner and softer than the copper's solid 1/2" band: its tones 1/1.2 lower at the same Q, the
stick's contact 1.2 x longer (a half-sine contact's spectrum, 0.15 ms -> 0.18 ms), the crack -6 dB. Kris chose F from
B (the copper's crack as it is), C (+6 dB), D, E (-3 dB, s 1.2 and 1.4) and F, then G over F: "rim sound seems louder at
lower velocities and then harder to hear at higher velocities and I think it should be the opposite".
Then each drum's crack by CRACK_DB (Kris, 2026-12-26, version I: "im only really hearing the rim click tone on the largest
roto-tom"): set against each drum's own partials, the 10"'s crack came out of the plugin about 8 dB under the 12"'s and
the 8"'s 2 dB under, and the smaller drums' own top covers it more; I sets each as easy to hear as the 12"'s against its
own ring in 2-16 kHz (H, the same crack out of the plugin, 8" +2.1 / 10" +8.2 dB, was not taken).
Run once, on the faux stereo models (2026-12-26), from the repo root: python3 tools/fit/roto_rim.py IN_DIR OUT_DIR
(IN_DIR resources/models as they were then; OUT_DIR then copied over them). Then tools/bake_kit.py."""
import sys, os, json, copy, tempfile, numpy as np
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0, ROOT+'/prototype'); import engine as E
IN, OUT = sys.argv[1], sys.argv[2]
SR=E.SR; W=int(0.02*SR); SH=1.2; DB=-6.0; TC=0.15e-3; VR=24.0
CRACK_DB={'TOM_950_Roto_8tom': 5.0, 'TOM_951_Roto_10tom': 6.2, 'TOM_952_Roto_12tom': 0.0}
Ef=lambda f,t: 1/np.sqrt(1+(2*np.asarray(f,float)*t)**4)
BC=[180*2**((k+0.5)/3) for k in range(24) if 180*2**(k/3)<19000]
cu=json.load(open(ROOT+'/resources/models/SNRE_960_Copper14x7_off.json')); C0=cu['articulations']['rim']['layers'][0]
def energy(m, art, j, nl):
    fd,p=tempfile.mkstemp(suffix='.json',dir='/tmp'); os.close(fd); json.dump(m,open(p,'w'))
    d=E.ModalDrum(p, variation=False, restrike_damp=False); os.remove(p); d.strike(1-j/(nl-1), art); y=d.render(W); return float((y**2).sum())
def parts(m, art, j, nl, S):
    a=copy.deepcopy(m); a.pop('stereo',None)
    for A in a['articulations'].values():
        for l in A['layers']: l.pop('transient_r',None); l.pop('noise_r',None)
    L=a['articulations'][art]['layers'][j]; amp=np.array(L['amp']); tr=copy.deepcopy(L['transient'])
    L['amp']=list(np.where(S,0.0,amp)); L['transient']={'modes':[],'pulses':[],'burst':[]}
    for b in L['noise']: b['peak_rms']=0.0
    eo=energy(a,art,j,nl); L['amp']=list(np.where(S,amp,0.0)); L['transient']=tr; return eo, energy(a,art,j,nl)
# the copper's balance at its hardest rim shot (crack: 2 kHz and up + contact, against the rest, 0-20 ms)
chi=np.array(C0['freq'])>=2000; eo,ec=parts(cu,'rim',0,len(cu['articulations']['rim']['layers']),chi); q0=ec/eo
for name in ('TOM_950_Roto_8tom','TOM_951_Roto_10tom','TOM_952_Roto_12tom'):
    m=json.load(open(os.path.join(IN,name+'.json'))); A=m['articulations']; RL=A['rim']['layers']; NR=len(RL)
    ah=np.max([np.array(l['amp']) for l in A['head']['layers']],0); ar=np.max([np.array(l['amp']) for l in RL],0)
    S=np.where((ah<1e-9)&(ar>0))[0]; mask=np.zeros(len(ah),bool); mask[S]=True
    C=[i for i in np.argsort(-np.array(C0['amp'])) if chi[i]][:len(S)]
    fh=np.array(C0['freq'])[C]/SH; dh=np.array(C0['decay'])[C]/SH; ahp=np.array(C0['amp'])[C]; phh=np.array(C0['phase'])[C]
    low=lambda L: np.sqrt(np.sum(np.where((~mask)&(np.array(L['freq'])<1000),np.array(L['amp']),0.0)**2))
    w0=low(RL[0]); s0=None
    for j,L in enumerate(RL):
        vel=1-j/(NR-1); speed=10**(-VR*(1-vel)**1.3/20); r=speed**-0.2; tj=TC*SH*r
        Rj=lambda f: Ef(f,tj)/Ef(f,TC)
        f=np.array(L['freq']); d=np.array(L['decay']); a=np.array(L['amp']); ph=np.array(L['phase'])
        f[S]=fh; d[S]=dh; ph[S]=phh; a[S]=ahp*Rj(fh)
        if 'glide_w' in L: gw=np.array(L['glide_w']); gw[S]=0.0; L['glide_w']=list(gw)
        t=copy.deepcopy(C0['transient'])
        t['modes']=[[x[0]/SH,x[1]/SH,x[2]*float(Rj(x[0]/SH)),x[3]] for x in t['modes']]
        t['pulses']=[[p[0],p[1]/(SH*r),p[2]/(SH*r)] for p in t['pulses']]
        t['burst']=[[b[0]*float(Rj(BC[k])),b[1],b[2]] for k,b in enumerate(t['burst'])]
        L['freq'],L['decay'],L['amp'],L['phase'],L['transient']=list(f),list(d),list(a),list(ph),t
        if j==0:   # the hardest layer: the crack at the copper's balance, then DB (F)
            eo,ec=parts(m,'rim',0,NR,mask); s0=np.sqrt(q0*eo/ec)*10**(DB/20)
        k=s0*low(L)/w0*10**(CRACK_DB[name]/20)
        a=np.array(L['amp']); a[S]*=k; L['amp']=list(a)
        t['modes']=[[x[0],x[1],x[2]*k,x[3]] for x in t['modes']]; t['pulses']=[[p[0],p[1],p[2]*k] for p in t['pulses']]; t['burst']=[[b[0]*k,b[1],b[2]] for b in t['burst']]
        if 'transient_r' in L: L['transient_r']=copy.deepcopy(t)
        print(name,'layer %d (velocity %.2f): contact x%.2f, crack scale %.2f'%(j,vel,r,k))
    for L in A['head']['layers']:
        f=np.array(L['freq']); d=np.array(L['decay']); f[S]=fh; d[S]=dh; L['freq'],L['decay']=list(f),list(d)
        if 'glide_w' in L: gw=np.array(L['glide_w']); gw[S]=0.0; L['glide_w']=list(gw)
    m['fix']=m.get('fix','')+' + rim shot crack and hoop ring from the copper\'s stick-on-steel rim shot, the hoop thinner (s 1.2), -6 dB, softer layers by the Hertz contact, the crack %+.1f dB (tools/fit/roto_rim.py, 2026-12-26)'%CRACK_DB[name]
    json.dump(m,open(os.path.join(OUT,name+'.json'),'w'))
