#!/usr/bin/env python3
"""C3 parity (MSX): every port the m0boy MSX runtime dispatches on in `sg1000_in`/`sg1000_out` (`case 0xNN`)
must be named (`$NN`) by `deepeel regs msx`.  Skipped (77) without the checkout.
usage: msx_regs_parity.py DEEPEEL M0BOY_DIR"""
import os, re, subprocess, sys

deepeel, m0boy = sys.argv[1], sys.argv[2]
src = os.path.join(m0boy, "targets/msx/runtime/msx.c")
if not os.path.exists(src):
    print("m0boy MSX runtime absent: skipped"); sys.exit(77)
text = subprocess.run([deepeel, "regs", "msx"], capture_output=True, text=True, check=True).stdout
named = set()
for m in re.finditer(r"\$([0-9A-Fa-f]{2})(?:-\$([0-9A-Fa-f]{2}))?\b", text):
    lo = int(m[1], 16); hi = int(m[2], 16) if m[2] else lo
    named.update(range(lo, hi + 1))
code = open(src).read()
used = set()
for name in ("uint8_t sg1000_in(uint8_t port) {", "void sg1000_out(uint8_t port, uint8_t v) {"):
    i = code.find(name)
    if i < 0: sys.exit(f"function not found: {name}")
    used |= {int(m[1], 16) for m in re.finditer(r"case 0x([0-9a-fA-F]{2})\b", code[i:code.find("\n}\n", i)])}
missing = sorted(a for a in used if a not in named)
for a in missing: print(f"registry misses port {a:02x}")
print(f"checked {len(used)} dispatched ports, {len(missing)} missing")
sys.exit(1 if missing else 0)
