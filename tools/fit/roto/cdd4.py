"""Decode Clavia ddrum4 CDD4 sample files (SMF sysex) to float arrays at 44.1 kHz, per velocity layer.
Format as documented in claude/ddrum4-SP-modal-drums-findings.md."""
import struct, sys
import numpy as np

def varlen(d, i):
    v = 0
    while True:
        b = d[i]; i += 1
        v = (v << 7) | (b & 0x7f)
        if not b & 0x80:
            return v, i

def sysex_blocks(path):
    d = open(path, 'rb').read()
    i = d.find(b'MTrk') + 8
    blocks = {}
    status = 0
    while i < len(d):
        dt, i = varlen(d, i)
        b = d[i]
        if b == 0xF0:
            ln, j = varlen(d, i + 1)
            msg = d[j:j + ln]; i = j + ln
            # 33 7F 05 00 <hi> <lo> <septets> F7
            if msg[:4] == b'\x33\x7f\x05\x00':
                blk = (msg[4] << 7) | msg[5]
                sept = msg[6:-1] if msg[-1] == 0xF7 else msg[6:]
                bits = ''.join(format(s & 0x7f, '07b') for s in sept)
                n = len(bits) // 8
                data = bytes(int(bits[k*8:k*8+8], 2) for k in range(n))
                blocks[blk] = data[:1020]
        elif b == 0xFF:
            ln, j = varlen(d, i + 2); i = j + ln
        else:
            break
    return blocks

def decode(path):
    blocks = sysex_blocks(path)
    h = blocks[0]
    name = h[:32].split(b'\0')[0].decode('latin1').strip()
    assert h[0x20:0x24] == b'CDD4', h[0x20:0x24]
    layers = []
    for k in range(16):
        o = 0x30C + 24 * k
        start, count = struct.unpack('>HH', h[o:o+4])   # start counted from block 1
        if count == 0 or start + count > max(blocks):
            break
        layers.append((start + 1, count))
    if not layers:   # a single-sample file: every data block, one layer
        layers = [(1, max(blocks))]
    out = []
    for start, count in layers:
        segs = []
        for b in range(start, start + count):
            blk = blocks[b]
            r = np.frombuffer(blk[:928], dtype=np.int8).astype(np.float64)
            x0 = np.array(struct.unpack('>44h', blk[928:1016]), dtype=np.float64)
            R, G, lam = blk[1016], blk[1017], blk[1018] / 128.0
            g = 2 ** ((G - 48) / 6) * 0.9873
            x = np.zeros(928)
            x[:44] = x0
            for n in range(44, 928):
                x[n] = r[n] / g + lam * x[n - 1]
            segs.append((x, 2 ** (R / 8)))
        # place blocks on the 44.1 kHz grid: block hop 880 block-samples, each block-sample = step output samples
        t = 0.0
        pts_t, pts_x = [], []
        for x, step in segs:
            n = 880
            tt = t + np.arange(n) * step
            pts_t.append(tt); pts_x.append(x[:n])
            t += n * step
        tt = np.concatenate(pts_t); xx = np.concatenate(pts_x)
        grid = np.arange(int(tt[-1]))
        y = np.interp(grid, tt, xx)
        y /= max(1e-9, np.max(np.abs(y)))
        out.append(y)
    return name, out

if __name__ == '__main__':
    for p in sys.argv[1:]:
        name, L = decode(p)
        print(p, repr(name), len(L), [len(y) for y in L])
