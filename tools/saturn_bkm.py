#!/usr/bin/env python3
"""BizHawk 1.x Saturn movie (.bkm) -> masks for the oracles.
usage: saturn_bkm.py MOVIE.bkm OUT_PREFIX
 writes OUT_PREFIX.p1 / .p2 : 2 bytes per frame, little-endian raw libretro joypad bits (lr_dsy with LR_MASK16=1, LR_MASKS_P2=...)
 and OUT_PREFIX.masks : deepeel's 8-bit layout for pad 1 (bit 6 = C).
Column order of a pad in the movie: Up Down Left Right Start X Y Z A B C L R (BkmMnemonicConstants, BizHawk).
Libretro ids as the Yabause libretro core maps them: Saturn X=RETRO_Y(1) A=RETRO_B(0) B=RETRO_A(8) Y=RETRO_X(9)
C=RETRO_R(11) Z=RETRO_L(10) Start=3 L trigger=L2(12) R trigger=R2(13)."""
import struct, sys
NAMES = "Up Down Left Right Start X Y Z A B C L R".split()
LR = {"Up": 4, "Down": 5, "Left": 6, "Right": 7, "Start": 3, "X": 1, "Y": 9, "Z": 10, "A": 0, "B": 8, "C": 11, "L": 12, "R": 13}
DP = {"Up": 0, "Down": 1, "Left": 2, "Right": 3, "B": 4, "A": 5, "C": 6, "Start": 7}
frames = [l.rstrip("\n").split("|") for l in open(sys.argv[1], encoding="latin-1") if l.startswith("|")]
pre = sys.argv[2]
out = [open(pre + ".p1", "wb"), open(pre + ".p2", "wb"), open(pre + ".masks", "wb")]
for f in frames:   # ['', reset-power, pad1, pad2, '']
    for port in range(2):
        m = 0
        for i, ch in enumerate(f[2 + port][:13]):
            if ch != "." and ch != " ": m |= 1 << LR[NAMES[i]]
        out[port].write(struct.pack("<H", m))
    d = 0
    for i, ch in enumerate(f[2][:13]):
        if ch not in ". " and NAMES[i] in DP: d |= 1 << DP[NAMES[i]]
    out[2].write(bytes([d]))
print(len(frames), "frames")
