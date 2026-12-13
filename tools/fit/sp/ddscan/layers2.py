"""CDD4 velocity layers per file, from the header's table (0x30C, 24-byte entries: u16 start from block 1, u16 count)."""
import sys, os, struct
sys.path.insert(0, '/home/claude/work/roto/tools')
from cdd4 import sysex_blocks
for p in sorted(sys.argv[1:]):
    bl = sysex_blocks(p); h = bl[0]
    name = h[:32].split(b'\0')[0].decode('latin1').strip()
    n = 0
    for k in range(16):
        o = 0x30C + 24 * k
        s, c = struct.unpack('>HH', h[o:o+4])
        if c == 0 or s + c > max(bl): break
        n += 1
    print(f'{n}\t{os.path.basename(p)[:-4]}\t{name}')
