#!/usr/bin/env python3
"""C3 parity: every absolute register address the owner's Saturn memory map names
(github.com/r043v/sega.saturn.memory.map, saturn.h) must be covered by
src/platform/saturn/registry.c, and a malformed address in the map is reported as a defect of
the map (never silently mapped).  Skipped (77) when the map checkout is absent.
usage: saturn_memmap_parity.py DEEPEEL MAP_DIR"""
import os, re, subprocess, sys

deepeel, mapdir = sys.argv[1], sys.argv[2]
header = os.path.join(mapdir, "saturn.h")
if not os.path.exists(header):
    print("memory map checkout absent: skipped"); sys.exit(77)

ranges = []
for line in subprocess.run([deepeel, "regs", "saturn"], capture_output=True, text=True, check=True).stdout.splitlines():
    m = re.match(r"\s+([0-9a-f]{8})-([0-9a-f]{8})\s", line)
    if m: ranges.append((int(m[1], 16), int(m[2], 16)))
if not ranges: sys.exit("empty registry")

defects, missing, checked = [], [], 0
for line in open(header):
    m = re.match(r"#define\s+(\w+)\s+\(\*\(u(?:8|16|32)\*\)(0x([0-9a-fA-F]+))\)", line)
    if not m: continue
    name, text, digits = m[1], m[2], m[3]
    if len(digits) != 8:           # the map's absolute addresses are 8 hex digits (0x2010xxxx)
        defects.append(f"{name} = {text}: not an 8-digit address"); continue
    addr = int(digits, 16) & 0x1fffffff
    checked += 1
    if not any(lo <= addr <= hi for lo, hi in ranges):
        missing.append(f"{name} {text}")

for d in defects: print("map defect:", d)
for x in missing: print("registry misses:", x)
print(f"checked {checked} addresses, {len(defects)} map defects, {len(missing)} missing")
sys.exit(1 if missing else 0)
