#!/usr/bin/env python3
"""C3 parity (Neo Geo Pocket): every I/O port the m0boy NGP runtime dispatches on in `io_read`/`io_write`
(`case 0xNN`) must fall inside a range named by `deepeel regs ws`.  Skipped (77) without the checkout.
usage: ngp_regs_parity.py DEEPEEL M0BOY_DIR"""
import os, re, subprocess, sys

deepeel, m0boy = sys.argv[1], sys.argv[2]
src = os.path.join(m0boy, "targets/ngp/runtime/ngp.c")
if not os.path.exists(src):
    print("m0boy NGP runtime absent: skipped"); sys.exit(77)
text = subprocess.run([deepeel, "regs", "ngp"], capture_output=True, text=True, check=True).stdout
cov = [(int(m[1], 16), int(m[2], 16)) for m in re.finditer(r"^\s+([0-9a-f]{6})-([0-9a-f]{6})\s", text, re.M)]
code = open(src).read()
bodies = []
for name in ("static uint8_t io_read(uint32_t addr) {", "static void io_write(uint32_t addr, uint8_t v) {"):
    i = code.find(name)
    if i < 0: sys.exit(f"function not found: {name}")
    bodies.append(code[i:code.find("\n}\n", i)])
used = sorted({int(m[1], 16) for b in bodies for m in re.finditer(r"case 0x([0-9a-fA-F]{2})\b", b) })
UNUSED = {0x21}   # io_read answers 0 on purpose: 'unused: the modelled timers read zero'
missing = [a for a in used if a not in UNUSED and not any(lo <= a <= hi for lo, hi in cov)]
for a in missing: print(f"registry misses port {a:02x}")
print(f"checked {len(used)} dispatched ports, {len(missing)} missing")
sys.exit(1 if missing else 0)
