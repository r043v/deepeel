import os
import struct
import sys

from .common import *  # noqa: F401,F403

def build_dos(out):
    import struct

    # mov ax, relocated segment; xor cx,cx; jz taken; mov bx,1111h;
    # taken: inc ax; mov ax,4c00h; int 21h.
    code = bytes.fromhex("b8 00 00 31 c9 74 03 bb 11 11 40 b8 00 4c cd 21")
    header = struct.pack("<14H", 0x5A4D, 32 + len(code), 1, 1, 2, 0x100,
                         0xFFFF, 0, 0x1000, 0, 0, 0, 28, 0)
    with open(os.path.join(out, "fix_dos.exe"), "wb") as target:
        target.write(header + struct.pack("<HH", 1, 0) + code + b"LE trailer")
