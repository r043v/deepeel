#!/usr/bin/env python3
"""C3 parity (NES): every I/O address the m0boy NES runtime dispatches on ($2000-$5FFF literals compared with
`at ==`) must fall inside a range or a literal named by `deepeel regs nes`.  Skipped (77) without the checkout.
usage: nes_regs_parity.py DEEPEEL M0BOY_DIR"""
import os, re, subprocess, sys

deepeel, m0boy = sys.argv[1], sys.argv[2]
src = os.path.join(m0boy, "targets/nes/runtime/nes.c")
if not os.path.exists(src):
    print("m0boy NES runtime absent: skipped"); sys.exit(77)
text = subprocess.run([deepeel, "regs", "nes"], capture_output=True, text=True, check=True).stdout
covered = []
for m in re.finditer(r"\$([0-9A-Fa-f]{4})(?:\s*-\s*\$([0-9A-Fa-f]{4}))?", text):
    lo = int(m[1], 16); hi = int(m[2], 16) if m[2] else lo
    covered.append((lo, hi))
used = sorted({int(m[1], 16) for m in re.finditer(r"\bat\s*==\s*0x([0-9A-Fa-f]{4})\b", open(src).read()) if 0x2000 <= int(m[1], 16) < 0x6000})
missing = [a for a in used if not any(lo <= a <= hi for lo, hi in covered)]
for a in missing: print(f"registry misses ${a:04X}")
print(f"checked {len(used)} dispatched addresses, {len(missing)} missing")
sys.exit(1 if missing else 0)
