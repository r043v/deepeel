#!/usr/bin/env python3
"""C3 parity (WonderSwan): every I/O port the m0boy WS runtime dispatches on in `in_ports`/`out_ports`
(`case 0xNN` at port >= $40) must fall inside a range named by `deepeel regs ws`.  Skipped (77) without the checkout.
usage: ws_regs_parity.py DEEPEEL M0BOY_DIR"""
import os, re, subprocess, sys

deepeel, m0boy = sys.argv[1], sys.argv[2]
src = os.path.join(m0boy, "targets/wonderswan/runtime/ws.c")
if not os.path.exists(src):
    print("m0boy WS runtime absent: skipped"); sys.exit(77)
text = subprocess.run([deepeel, "regs", "ws"], capture_output=True, text=True, check=True).stdout
cov = [(int(m[1], 16), int(m[2], 16)) for m in re.finditer(r"^\s+([0-9a-f]{4})-([0-9a-f]{4})\s", text, re.M)]
code = open(src).read()
bodies = []
for name in ("static uint8_t in_ports(Ws *ws, uint16_t port)\n{", "static void out_ports(Ws *ws, uint16_t port, uint8_t value)\n{"):
    i = code.find(name)
    if i < 0: sys.exit(f"function not found: {name}")
    bodies.append(code[i:code.find("\n}\n", i)])
used = sorted({int(m[1], 16) for b in bodies for m in re.finditer(r"case 0x([0-9a-fA-F]{2})\b", b) if int(m[1], 16) >= 0x40})
missing = [a for a in used if not any(lo <= a <= hi for lo, hi in cov)]
for a in missing: print(f"registry misses port {a:02x}")
print(f"checked {len(used)} dispatched ports, {len(missing)} missing")
sys.exit(1 if missing else 0)
