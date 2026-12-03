#!/usr/bin/env python3
"""C3 parity (GP32): every peripheral base address `#define NAME 0x1xxxxxxxu` of the m0boy S3C2400 model must fall
inside (or whose 1 MiB window holds) a range named by `deepeel regs gp32`.  Skipped (77) without the checkout.
usage: gp32_regs_parity.py DEEPEEL M0BOY_DIR"""
import os, re, subprocess, sys

deepeel, m0boy = sys.argv[1], sys.argv[2]
src = os.path.join(m0boy, "targets/gp32/runtime/s3c2400.c")
if not os.path.exists(src):
    print("m0boy GP32 runtime absent: skipped"); sys.exit(77)
text = subprocess.run([deepeel, "regs", "gp32"], capture_output=True, text=True, check=True).stdout
cov = [(int(m[1], 16), int(m[2], 16)) for m in re.finditer(r"^\s+([0-9a-f]{8})-([0-9a-f]{8})\s", text, re.M)]
used = {m[1]: int(m[2], 16) for m in re.finditer(r"#define\s+(\w+)\s+0x(1[0-9a-fA-F]{7})u", open(src).read())
        if m[1] != "DMA_ADDRESS"}   # DMA_ADDRESS is a 29-bit mask, not a register
missing = {n: a for n, a in used.items() if not any(a <= hi and lo < a + 0x100000 and lo >= a & ~0xFFFFF for lo, hi in cov)}
for n, a in missing.items(): print(f"registry misses {n} = {a:08x}")
print(f"checked {len(used)} peripheral bases, {len(missing)} missing")
sys.exit(1 if missing else 0)
