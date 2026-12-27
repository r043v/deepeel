import os
import struct
import sys

from .common import *  # noqa: F401,F403

def build_ngp(out):
    # Neo Geo Pocket (TLCS-900H): header (entry $200030, mono), a byte store to
    # work RAM ($4000), then jr eq forked both ways (each side halts).  The
    # interpreter byte order applies: the (mem) operand bytes precede the op byte.
    rom = bytearray(0x1000)
    rom[0x00:0x1C] = b"DEEPEEL FIXTURE - NEO GEO POCKET..."[:28]
    rom[0x1C:0x1F] = bytes([0x30, 0x00, 0x20])   # entry $200030 (LE24)
    rom[0x20:0x22] = b"\x01\x00"                 # catalog word
    rom[0x23] = 0x00                             # colour mode: mono (NGP)
    rom[0x24:0x2A] = b"DPNGP"                    # the 12-byte name (printable run)
    code = bytes([
        0x21, 0x7F,              # $200030: ld a,$7F
        0xF1, 0x00, 0x40, 0x41,  # $200032: ld ($4000),a (d16 mode, op byte last)
        0x66, 0x05,              # $200036: jr eq,+5 -> $20003D (fork site; Z is clear at reset)
        0x05,                    # $200038: halt (fall side)
        0x00, 0x00, 0x00, 0x00,  # $200039-$20003C: padding (nops)
        0x05,                    # $20003D: halt (jump side)
    ])
    rom[0x30:0x30 + len(code)] = code
    with open(os.path.join(out, "fix_ngp_branch.ngp"), "wb") as f:
        f.write(rom)
    build_ngp_flash(out)


def build_ngp_flash(out):
    # Neo Geo Pocket flash command sequence on a synthetic colour cart:
    # unlock AA@5555 / 55@2AAA, reset F0, sector erase 80 then AA/55 and
    # 30@$220000, read back $FF, program $42 at $220123 and read it back.
    # Results land in work RAM $4000..$4002 so the host test can check them.
    rom = bytearray(b"\x12" * 0x40000)
    rom[0x00:0x1C] = b"DEEPEEL NGP FLASH FIX"[:0x1C].ljust(0x1C, b" ")
    rom[0x1C:0x1F] = bytes([0x00, 0x01, 0x20])   # entry $200100 (LE24)
    rom[0x20:0x22] = b"\x01\x00"
    rom[0x23] = 0x10                              # colour
    rom[0x24:0x30] = b"DPNGPFLASH\x00\x00"

    def ld_mem_imm8(addr, imm):  # F2 (nn24) 00 imm8
        return bytes([0xF2, addr & 0xFF, (addr >> 8) & 0xFF, (addr >> 16) & 0xFF, 0x00, imm & 0xFF])

    def ld_a_mem(addr):          # C2 (nn24) 21: LD A,(mem)
        return bytes([0xC2, addr & 0xFF, (addr >> 8) & 0xFF, (addr >> 16) & 0xFF, 0x21])

    def ld_mem_a(addr):          # F2 (nn24) 41: LD (mem),A
        return bytes([0xF2, addr & 0xFF, (addr >> 8) & 0xFF, (addr >> 16) & 0xFF, 0x41])

    code = bytearray()
    # the cart starts with $12 everywhere; the erase sequence must clear its sector
    for addr, val in ((0x205555, 0xAA), (0x202AAA, 0x55), (0x205555, 0xF0),
                      (0x205555, 0xAA), (0x202AAA, 0x55), (0x205555, 0x80),
                      (0x205555, 0xAA), (0x202AAA, 0x55), (0x220000, 0x30)):
        code += ld_mem_imm8(addr, val)
    code += ld_a_mem(0x220000) + ld_mem_a(0x4000)
    code += ld_a_mem(0x220001) + ld_mem_a(0x4001)
    for addr, val in ((0x205555, 0xAA), (0x202AAA, 0x55),
                      (0x205555, 0xA0), (0x220123, 0x42)):
        code += ld_mem_imm8(addr, val)
    code += ld_a_mem(0x220123) + ld_mem_a(0x4002)
    code += bytes([0x05])   # halt
    rom[0x100:0x100 + len(code)] = code
    with open(os.path.join(out, "fix_ngp_flash.ngp"), "wb") as f:
        f.write(rom)
