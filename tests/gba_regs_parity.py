#!/usr/bin/env python3
"""Parity (GBA): every I/O offset the m0boy bus decodes in a `case` must belong to a register named by
`deepeel regs gba`.  Skipped (77) without the checkout.  usage: gba_regs_parity.py DEEPEEL M0BOY_DIR"""
import os, re, subprocess, sys

src = os.path.join(sys.argv[2], "targets/gba/runtime/gba_bus.c")
if not os.path.exists(src):
    print("m0boy GBA runtime absent: skipped"); sys.exit(77)
text = subprocess.run([sys.argv[1], "regs", "gba"], capture_output=True, text=True, check=True).stdout
known = [(int(m[1], 16), int(m[2], 16)) for m in re.finditer(r"^\s+([0-9a-f]{8})-([0-9a-f]{8})\s", text, re.M)]
unused = {0x136, 0x142, 0x15a, 0x206, 0x20a, 0x302}   # holes that read as zero
used = {int(v, 16) for v in re.findall(r"case 0x([0-9a-f]{2,3}):", open(src).read())} - unused
missing = [a for a in sorted(used) if not any(lo <= 0x04000000 + a <= hi for lo, hi in known)]
for a in missing: print(f"registry misses {0x04000000 + a:08x}")
print(f"checked {len(used)} offsets, {len(missing)} missing")
sys.exit(1 if missing or not used else 0)
