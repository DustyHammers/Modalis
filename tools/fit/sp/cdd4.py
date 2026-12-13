"""Clavia ddrum4 (CDD4) sysex-in-SMF decoder (reverse engineered 2026-11).
Sysex: F0 33 7F 05 00 hi lo <1166 septets> F7 ; septets form an MSB-first bitstream -> 1020 bytes.
Block 0 = header: name @0, 'CDD4' @0x20, u32 size @0x24, layer table @0x30C stride 24 (u16 startBlk, u16 nBlk).
Data block (1020 bytes) = 928 samples at a per-block rate:
   [0:928]     int8 r[n]  = g*(x[n]-lam*x[n-1])  (pre-emphasised residual)
   [928:1016]  44 x int16 BE = exact x[0..43] (overlap with previous block)
   [1016]      R : sample step = 2^(R/8) output samples (variable-rate: tails stored at lower rate)
   [1017]      G : g = 2^((G-48)/6)*0.9873
   [1018]      lam*128
Hop between blocks = 880 block-samples; blocks overlap by 48.
"""
import sys, numpy as np
sys.path.insert(0,'/home/claude/work')
from midparse import events
HOP=880
def block_bytes(p):
    bits=np.unpackbits(np.frombuffer(bytes(p),dtype=np.uint8)[:,None],axis=1)[:,1:].ravel()
    return np.packbits(bits[:len(bits)//8*8]).tobytes()
def decode_block(b, gscale=0.9873):
    r=np.frombuffer(b[:928],dtype=np.int8).astype(np.float64)
    s=np.frombuffer(b[928:1016],dtype='>i2').astype(np.float64)
    G=b[1017]; lam=b[1018]/128.0
    g=2**((G-48)/6)*gscale
    x=np.empty(928); x[:44]=s
    for n in range(44,928): x[n]=r[n]/g+lam*x[n-1]
    return x
def lanczos_interp(x, pos, a=12):
    """bandlimited interpolation of uniform x at fractional positions pos (scale<=1 handled by caller)."""
    i0=np.floor(pos).astype(int); out=np.zeros(len(pos))
    for k in range(-a+1,a+1):
        idx=i0+k; t=pos-idx
        w=np.sinc(t)*np.sinc(t/a)
        valid=(idx>=0)&(idx<len(x))
        out[valid]+=w[valid]*x[idx[valid]]
    return out
def render_layer(blocks):
    """blocks: list of raw 1020-byte blocks for one layer -> float array at 44.1k"""
    X=[decode_block(b) for b in blocks]; dts=[2**(b[1016]/8) for b in blocks]
    T=[0.0]
    for dt in dts[:-1]: T.append(T[-1]+HOP*dt)
    total=T[-1]+HOP*dts[-1]
    n=int(total); y=np.zeros(n); wsum=np.zeros(n)
    # each block covers [T_k, T_k + 927*dt_k]; crossfade over the 48-sample overlap
    for k,(x,dt,t0) in enumerate(zip(X,dts,T)):
        tend=t0+927*dt
        ts=np.arange(int(np.ceil(t0)),min(n,int(np.floor(tend))+1))
        pos=(ts-t0)/dt
        v=lanczos_interp(x,pos)
        w=np.ones(len(ts))
        ov=48*dt  # overlap span in output samples
        if k>0: w*=np.clip((ts-t0)/ (44*dt),0,1)          # fade in over snippet region
        if k<len(X)-1: w*=np.clip((t0+924*dt-ts)/(44*dt),0,1)  # fade out over next snippet region
        y[ts]+=w*v; wsum[ts]+=w
    y=np.where(wsum>1e-6,y/np.maximum(wsum,1e-6),0)
    return y
def load(path):
    pay=[e[2][6:-1] for e in events(path) if e[0]=='sysex' and e[2][:3]==b'\x33\x7f\x05']
    hdr=block_bytes(pay[0])
    name=hdr[:32].split(b'\0')[0].decode('latin1')
    assert hdr[0x20:0x24]==b'CDD4'
    blocks=[block_bytes(p)[:1020] for p in pay[1:]]
    layers=[]
    for k in range(10):
        o=0x30C+24*k; st=int.from_bytes(hdr[o:o+2],'big'); ln=int.from_bytes(hdr[o+2:o+4],'big')
        if ln: layers.append((st,ln))
    if not layers: layers=[(0,len(blocks))]
    out=[(render_layer(blocks[st:st+ln])/32768).astype(np.float32) for st,ln in layers]
    return name,out,hdr,blocks
