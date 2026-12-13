"""List CDD4 files with their velocity layer counts (header only)."""
import sys, os, struct, json
sys.path.insert(0, '/home/claude/work/roto/tools')
from cdd4 import sysex_blocks
out = []
for p in sorted(sys.argv[1:]):
    try:
        bl = sysex_blocks(p); h = bl[0]
        name = h[:32].split(b'\0')[0].decode('latin1').strip()
        n = 0; lens = []
        for k in range(16):
            o = 0x30C + 24 * k
            s, c = struct.unpack('>HH', h[o:o+4])
            if c == 0 or s == 0 or s + c > max(bl) + 1: break
            n += 1; lens.append(c)
        out.append((os.path.basename(p), name, n, len(bl) - 1))
    except Exception as e:
        out.append((os.path.basename(p), 'ERROR ' + str(e)[:40], -1, 0))
json.dump(out, open('/home/claude/work/ddscan/perc.json', 'w'))
for f, nm, n, b in out: print(f'{n:2d}  {f}  [{nm}]')
