#!/usr/bin/env python3
"""dsydiff.py A.dsy B.dsy [domain]: count differing frames of a DSY pair (same domain), list the first ones."""
import struct, sys
def rd(p, dom):
    b = open(p, 'rb').read(); o = 4; out = {}
    while o < len(b):
        fr, n = struct.unpack_from('<IH', b, o); o += 6
        for _ in range(n):
            l = b[o]; nm = b[o+1:o+1+l].decode(); o += 1 + l; sz = struct.unpack_from('<I', b, o)[0]; o += 4
            if nm == dom: out[fr] = b[o:o+sz]
            o += sz
    return out
dom = sys.argv[3] if len(sys.argv) > 3 else 'wram'
a, b = rd(sys.argv[1], dom), rd(sys.argv[2], dom)
bad = [f for f in sorted(a) if f in b and a[f] != b[f]]
print(len(a), len(bad), bad[:12])
