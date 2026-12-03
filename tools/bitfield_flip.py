#!/usr/bin/env python3
"""Reverse the member order of C bitfield declarations (LSB-first <-> MSB-first).

The Saturn memory map declares bitfields LSB-first (bit 0 first, as vdp2.h) except vdp1.h (MSB-first, SH-2 GCC order).
Each run of consecutive `type name : width;` lines is cut into storage units (the declared type's width: u8/u16/u32,
uint8_t.., unsigned char/short/int) and every unit is reversed in place; the lines keep their own text.
Usage: bitfield_flip.py FILE [-o OUT]    (default: print to stdout; --check: exit 1 when a unit is not filled exactly)
"""
import re, sys

MEMBER = re.compile(r'^(\s*)((?:enum\s+\S+|unsigned\s+(?:char|short|int|long)|\w+))\s+(?:\w+\s*)?:\s*(\d+)\s*;')
WIDTH = {"u8": 8, "u16": 16, "u32": 32, "uint8_t": 8, "uint16_t": 16, "uint32_t": 32, "int8_t": 8, "int16_t": 16, "int32_t": 32,
         "char": 8, "short": 16, "int": 32, "unsigned char": 8, "unsigned short": 16, "unsigned int": 32}

def unit_bits(ty):
    ty = re.sub(r'\s+', ' ', ty.strip())
    return WIDTH.get(ty, 32 if ty.startswith("enum") else None)

def flip(lines):
    out, run, bad = [], [], 0
    def flush():
        nonlocal run, bad
        unit, used = [], 0
        for ln, w, ub in run:
            unit.append(ln); used += w
            if used >= ub:
                bad += used != ub
                out.extend(reversed(unit)); unit, used = [], 0
        if unit: bad += 1; out.extend(unit)   # a partly filled unit is kept as written
        run = []
    for line in lines:
        m = MEMBER.match(line)
        ub = unit_bits(m.group(2)) if m else None
        if m and ub:
            run.append((line, int(m.group(3)), ub))
        else:
            flush(); out.append(line)
    flush()
    return out, bad

def main(argv):
    if len(argv) < 2: print(__doc__); return 2
    src = open(argv[1]).read().split("\n")
    out, bad = flip(src)
    if "--check" in argv: print(f"{bad} storage unit(s) not exactly filled"); return 1 if bad else 0
    text = "\n".join(out)
    if "-o" in argv: open(argv[argv.index("-o") + 1], "w").write(text)
    else: sys.stdout.write(text)
    if bad: print(f"warning: {bad} storage unit(s) not exactly filled, kept as written", file=sys.stderr)
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv))
