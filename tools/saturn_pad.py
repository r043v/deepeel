#!/usr/bin/env python3
"""BizHawk Saturn movie (.bk2 or .bkm) -> native deepeel pad masks (2 bytes per frame, little endian) for pad 1.
usage: saturn_pad.py MOVIE OUT.pad
mask bits: 1 Up, 2 Down, 4 Left, 8 Right, 0x10 A, 0x20 B, 0x40 C, 0x80 Start, 0x100 X, 0x200 Y, 0x400 Z, 0x800 L, 0x1000 R.
Used as YMIR_PAD for tools/ymir_hwtrace and as --dsy-pad for deepeel saturn explore."""
import sys, zipfile
V = {"Up": 1, "Down": 2, "Left": 4, "Right": 8, "A": 0x10, "B": 0x20, "C": 0x40, "Start": 0x80,
     "X": 0x100, "Y": 0x200, "Z": 0x400, "L": 0x800, "R": 0x1000}
path = sys.argv[1]
if zipfile.is_zipfile(path):
    names = "Up Down Left Right Start A B C X Y Z L R".split()
    with zipfile.ZipFile(path) as z:
        lines = z.read("Input Log.txt").decode("utf-8-sig").splitlines()
else:
    names = "Up Down Left Right Start X Y Z A B C L R".split()
    lines = open(path, encoding="latin-1").read().splitlines()
with open(sys.argv[2], "wb") as out:
    for line in lines:
        if not line.startswith("|"):
            continue
        field = line.split("|")[2]
        mask = sum(V[n] for n, c in zip(names, field) if c not in ". ")
        out.write(mask.to_bytes(2, "little"))
