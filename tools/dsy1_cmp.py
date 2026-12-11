#!/usr/bin/env python3
"""Compare two DSY1 captures frame by frame, tolerating a +-W frame phase offset (different frame boundaries).
usage: dsy1_cmp.py REF.dsy CAND.dsy [--domain wram] [--window 2] [--limit 0x800]"""
import struct, sys
def rd(p):
    d = open(p, 'rb').read(); o = 4; fr = []
    while o < len(d):
        f, nd, _ = struct.unpack_from('<IBB', d, o); o += 6; doms = {}
        for _ in range(nd):
            l = d[o]; n = d[o+1:o+1+l].decode(); o += 1 + l; sz = struct.unpack_from('<I', d, o)[0]; o += 4; doms[n] = d[o:o+sz]; o += sz
        fr.append(doms)
    return fr
a = sys.argv[1:]; dom = a[a.index('--domain')+1] if '--domain' in a else 'wram'
W = int(a[a.index('--window')+1]) if '--window' in a else 2
r, c = rd(a[0]), rd(a[1]); n = min(len(r), len(c)); lim = int(a[a.index('--limit')+1], 0) if '--limit' in a else None
def diff(x, y): return sum(p != q for p, q in zip(x[:lim], y[:lim]))
bad = 0; first = None
for i in range(W, n - W):
    m = min(diff(r[i][dom], c[j][dom]) for j in range(i - W, i + W + 1))
    if m > 0: bad += 1
    if m > 8 and first is None: first = i
print(f"frames {n}, frames with unexplained diff (+-{W}): {bad}, first with >8 bytes: {first}")
