#!/usr/bin/env python3
"""Report the ROM ranges no technique covered, from a deepeel coverage.bin.

Flags: 1 natural exec, 2 forced, 4 copied, 8 compressed, 16 data read,
32 static closure, 64+ other evidence.  A byte with flag 0 is unused by every
observed path; runs of 0x00/0xFF among them are classified as padding.
Usage: rom_unused.py coverage.bin ROM [min_run] [bank_size]
"""
import sys, struct

def main():
    cov = open(sys.argv[1], 'rb').read()
    rom = open(sys.argv[2], 'rb').read()
    min_run = int(sys.argv[3]) if len(sys.argv) > 3 else 256
    bank = int(sys.argv[4], 0) if len(sys.argv) > 4 else 0x8000
    magic, size = struct.unpack_from('<II', cov)
    if magic != 0x31564F43: sys.exit('not a COV1 file')
    fl = cov[8:8 + size]
    off = 512 if len(rom) % 1024 == 512 else 0   # copier header
    rom = rom[off:off + size]
    n = min(len(fl), len(rom))
    cnt = {'covered': 0, 'padding': 0, 'unused': 0}
    runs = []; start = None
    for i in range(n + 1):
        un = i < n and fl[i] == 0
        if un and start is None: start = i
        if not un and start is not None:
            seg = rom[start:i]
            pad = len(set(seg)) == 1 and seg[0] in (0, 0xFF)
            cnt['padding' if pad else 'unused'] += i - start
            if i - start >= min_run: runs.append((start, i, 'padding' if pad else 'unused'))
            start = None
    cnt['covered'] = n - cnt['padding'] - cnt['unused']
    print(f"ROM {n} bytes: covered {cnt['covered']} ({100*cnt['covered']/n:.1f}%), "
          f"padding {cnt['padding']}, unused {cnt['unused']} ({100*cnt['unused']/n:.1f}%)")
    print(f"runs >= {min_run} bytes: {len(runs)}")
    for a, b, k in runs:
        print(f"  {k:7} bank {a//bank:02x} {a%bank:04x}-{(b-1)%bank:04x} off {a:06x}-{b-1:06x} ({b-a} bytes)")

main()
