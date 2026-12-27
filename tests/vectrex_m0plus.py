#!/usr/bin/env python3
"""Vectrex and Cortex-M0+ machines in deepeel: synthetic firmware, coverage v1."""
import pathlib
import struct
import subprocess
import sys

root = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "/tmp/deepeel_vx_m0")
root.mkdir(parents=True, exist_ok=True)
cli = sys.argv[1]

def run(*args):
    return subprocess.run([str(a) for a in args], capture_output=True, text=True,
                          timeout=120, check=True).stdout

# Vectrex: header "g GCE 2026", 0x80, 0, entry at 14; LDA #0; STA $80;
# BEQ taken (+2, skips LDA #$FF); INCA; STA $81; BRA *.
cart = bytearray(b"\xff" * 64)
hdr = b"g GCE 2026" + bytes([0x80, 0, 0, 0])
cart[:len(hdr)] = hdr
code = bytes([0x86, 0, 0x97, 0x80, 0x27, 2, 0x86, 0xFF, 0x4C,
              0x97, 0x81, 0x20, 0xFE])
cart[14:14 + len(code)] = code
vx = root / "vxfix.vec"
vx.write_bytes(cart)
vcov = root / "vx.cov"
run(cli, "vectrex", "explore", vx, "--cov", vcov, "--max-total", "200000",
    "--max-steps", "200")
lines = vcov.read_text().splitlines()
assert lines and lines[0].startswith("# deepeel vectrex coverage v1"), lines[:2]
rows = [l.split() for l in lines if l and not l.startswith("#")]
assert any(r[2] == "21" for r in rows), rows[:5]
assert any(int(r[0], 16) * 0x4000 + (int(r[1], 16) & 0x3FFF) == 14 for r in rows)

# Cortex-M0+ META: flash 0x4000, reset 0x4009; movs r0,#1; movs r1,#2;
# adds r0,r0,r1; cmp r0,#3; bne +1 (taken on forced path); movs r0,#4; b .;
# fail movs r0,#255; b .
fw = bytearray([0xff] * 32)
struct.pack_into("<II", fw, 0, 0x20000100, 0x4009)
ops = [0x2001, 0x2102, 0x1840, 0x2803, 0xD101, 0x2004, 0xE7FE, 0x20FF, 0xE7FE]
struct.pack_into("<" + "H" * len(ops), fw, 8, *ops)
binf = root / "m0fix.bin"
binf.write_bytes(fw)
mcov = root / "m0.cov"
run(cli, "m0plus", "explore", binf, "--board", "meta", "--cov", mcov,
    "--max-total", "200000", "--max-steps", "200")
mlines = mcov.read_text().splitlines()
assert mlines and mlines[0].startswith("# deepeel meta coverage v1"), mlines[:2]
mrows = [l.split() for l in mlines if l and not l.startswith("#")]
assert any(r[2] == "21" for r in mrows), mrows[:5]
assert any(int(r[0], 16) * 0x4000 + (int(r[1], 16) & 0x3FFF) == 8 for r in mrows)
print("vectrex/m0plus coverage ok")

# a handler no run takes (vector 40, an interrupt that never fires) is still explored from the vector table
ws = [0x20008000, 0x4101] + [0] * 46
ws[40] = 0x4111
fwv = struct.pack("<48I", *ws) + bytes(64)
fwv += bytes(0x100 - len(fwv)) + struct.pack("<8H", 0xe7fe, 0, 0, 0, 0, 0, 0, 0)          # 0x4100: B .
fwv += struct.pack("<2H", 0x2001, 0x4770)                                                  # 0x4110: MOVS r0, #1 ; BX lr
vbin, vcov2 = root / "vectors.bin", root / "vectors.cov"
vbin.write_bytes(fwv)
run(cli, "m0plus", "explore", vbin, "--board", "meta", "--cov", vcov2, "--max-total", "200000")
starts = {int(w[1], 16) + int(w[0], 16) * 0x4000 for w in (l.split() for l in vcov2.read_text().splitlines()[1:])
          if int(w[2], 16) & 32}
assert {0x100, 0x110, 0x112} <= starts, sorted(map(hex, starts))
