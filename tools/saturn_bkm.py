#!/usr/bin/env python3
"""BizHawk Saturn movie (.bkm or .bk2) -> masks for the oracles.
usage: saturn_bkm.py MOVIE OUT_PREFIX
 writes OUT_PREFIX.p1 / .p2 : 2 bytes per frame, little-endian raw libretro joypad bits (lr_dsy with LR_MASK16=1, LR_MASKS_P2=...)
 and OUT_PREFIX.masks : the legacy BizHawk driver's 8-bit layout for pad 1 (bit 4 = B, bit 5 = A, bit 6 = C).
 The legacy masks are not native deepeel --dsy-pad inputs.
Column order of a pad in the movie: Up Down Left Right Start X Y Z A B C L R (BkmMnemonicConstants, BizHawk).
Libretro ids as the Yabause libretro core maps them: Saturn X=RETRO_Y(1) A=RETRO_B(0) B=RETRO_A(8) Y=RETRO_X(9)
C=RETRO_R(11) Z=RETRO_L(10) Start=3 L trigger=L2(12) R trigger=R2(13)."""
import struct, sys, zipfile
NAMES = "Up Down Left Right Start X Y Z A B C L R".split()
LR = {"Up": 4, "Down": 5, "Left": 6, "Right": 7, "Start": 3, "X": 1, "Y": 9, "Z": 10, "A": 0, "B": 8, "C": 11, "L": 12, "R": 13}
DP = {"Up": 0, "Down": 1, "Left": 2, "Right": 3, "B": 4, "A": 5, "C": 6, "Start": 7}
path = sys.argv[1]
bk2 = zipfile.is_zipfile(path)
if bk2:
    NAMES = "Up Down Left Right Start A B C X Y Z L R".split()
    with zipfile.ZipFile(path) as archive:
        lines = archive.read("Input Log.txt").decode("utf-8-sig").splitlines()
    key = "LogKey:#Power|Reset|Previous Disk|Next Disk|"
    for port in (1, 2):
        key += "#" + "".join(f"P{port} {name}|" for name in NAMES)
    if key not in lines:
        sys.exit("Unsupported Saturn BK2 controller layout")
else:
    with open(path, encoding="latin-1") as movie:
        lines = movie.read().splitlines()
frames = [line.split("|") for line in lines if line.startswith("|")]
if not frames:
    sys.exit("Saturn movie contains no input frames")
for index, frame in enumerate(frames, 1):
    if len(frame) != 5 or len(frame[2]) != 13 or len(frame[3]) != 13 or frame[4]:
        sys.exit(f"Invalid Saturn input at frame {index}")
    if len(frame[1]) != (4 if bk2 else 1) or frame[1].strip(". "):
        sys.exit(f"Unsupported Saturn system command at frame {index}")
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
