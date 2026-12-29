"""Neo Geo cartridge with two P-ROM banks behind the $200000 window (68000 plan, step M1).

The same CPU addresses hold different code in bank A and bank B.  The program
logs one word per routine into work RAM, checks the log itself and ends on a
STOP whose address says whether every word came from the mapped bank.
"""
import os
import zipfile

from .common import *  # noqa: F401,F403

WINDOW = 0x200000
BANK_A, BANK_B = 0x100000, 0x200000          # offsets in the P ROM
LOG = (0xA001, 0xB001, 0xA001, 0xA002, 0xB002, 0xB004, 0xB005, 0xB006)
ENTRY = 0x122
B_INSNS = 10                                 # instructions the program runs from bank B


def _asm(rom, at, *words):
    for w in words:
        rom[at:at + 2] = (w & 0xFFFF).to_bytes(2, "big")
        at += 2
    return at


def _long(v):
    return (v >> 16) & 0xFFFF, v & 0xFFFF


def neogeo_boot():
    p = bytearray([0xFF]) * 0x300000
    p[0:4] = (0x0010F300).to_bytes(4, "big")
    p[4:8] = ENTRY.to_bytes(4, "big")
    for v in range(2, 64):
        p[v * 4:v * 4 + 4] = (0x710).to_bytes(4, "big")
    for v in (0x64, 0x68, 0x6C):                            # VBlank, raster, power-on
        p[v:v + 4] = (0x700).to_bytes(4, "big")
    p[0x100:0x108] = b"NEO-GEO\0"
    p[0x108:0x10A] = b"\0\1"
    p[0x114] = 0
    for off in (0x116, 0x11A, 0x11E):
        p[off:off + 4] = (0x200).to_bytes(4, "big")
    p[0x200:0x210] = b"SYNTHETIC BANKS "
    _asm(p, 0x700, 0x33FC, 0x0007, 0x003C, 0x000C, 0x4E73)  # acknowledge all; RTE
    _asm(p, 0x710, 0x4E73)                                  # RTE

    # The HLE BIOS runs a whole frame of the cartridge inside its boot, before anything is
    # observed: wait for three VBlanks first, in a loop whose every instruction repeats (D2
    # is 0 as the BIOS leaves it), so that the program itself runs under observation.
    pc = _asm(p, ENTRY, 0x13FC, 0, *_long(0x3A0013))        # the cartridge's own vectors
    pc = _asm(p, pc, 0x4E72, 0x2000)                        # STOP #$2000
    pc = _asm(p, pc, 0x5242)                                # ADDQ.W #1,D2
    pc = _asm(p, pc, 0x0C42, 3)                             # CMPI.W #3,D2
    at = pc
    pc = _asm(p, pc, 0x6600, ENTRY - (at + 2))              # BNE.W entry
    pc = _asm(p, pc, 0x46FC, 0x2700)                        # MOVE.W #$2700,SR
    return p, pc


def neogeo_banks_program():
    """(P ROM as the 68000 reads it, address after the passing STOP)"""
    p, pc = neogeo_boot()
    select = lambda at, bank: _asm(p, at, 0x13FC, bank, *_long(0x2FFFF1))   # MOVE.B #bank,$2FFFF1
    call = lambda at, to: _asm(p, at, 0x4EB9, *_long(to))                   # JSR abs.l
    # run, with bank A mapped, what follows each switch in bank A: the translation then
    # holds it, and only the bank check keeps the program from running on into it
    pc = _asm(p, pc, 0x41F9, *_long(0x100800))              # LEA $100800,A0 (scratch)
    for at in (0x10C, 0x208, 0x308):
        pc = call(pc, WINDOW + at)
    pc = _asm(p, pc, 0x363C, 0)                             # MOVE.W #0,D3: the callee below leaves A mapped
    pc = call(pc, WINDOW + 0x400)
    pc = _asm(p, pc, 0x41F9, *_long(0x100000))              # LEA $100000,A0
    pc = call(pc, WINDOW)                                   # A
    pc = select(pc, 1)
    pc = call(pc, WINDOW)                                   # B
    pc = select(pc, 0)
    pc = call(pc, WINDOW)                                   # A again
    pc = call(pc, WINDOW + 0x100)                           # A switches to B, falls through into B
    pc = select(pc, 0)
    pc = call(pc, WINDOW + 0x200)                           # A switches to B before its RTS
    pc = select(pc, 0)
    pc = call(pc, WINDOW + 0x300)                           # A switches to B before a branch
    pc = select(pc, 0)
    pc = _asm(p, pc, 0x363C, 1)                             # MOVE.W #1,D3
    pc = call(pc, WINDOW + 0x400)                           # A calls the fixed program, which switches: back into B
    fails = []
    for i, word in enumerate(LOG):
        pc = _asm(p, pc, 0x0C79, word, *_long(0x100000 + 2 * i))           # CMPI.W
        fails.append(pc)
        pc = _asm(p, pc, 0x6600, 0)                                        # BNE.W fail
    pc = _asm(p, pc, 0x4E72, 0x2700)                        # STOP: passed
    passed = pc
    for at in fails:
        _asm(p, at + 2, pc - (at + 2))
    _asm(p, pc, 0x4E72, 0x2700)                             # STOP: failed

    log = lambda at, word: _asm(p, at, 0x30FC, word)        # MOVE.W #word,(A0)+
    rts = lambda at: _asm(p, at, 0x4E75)
    for base, word in ((BANK_A, 0xA001), (BANK_B, 0xB001)):
        rts(log(base, word))
    # +$100: A logs, selects B; the next instruction differs in the two banks
    at = log(BANK_A + 0x100, 0xA002)
    at = select(at, 1)
    rts(log(at, 0xDEAD))
    at = log(BANK_B + 0x100, 0xDEAD)
    at = select(at, 1)
    rts(log(at, 0xB002))
    # +$200: in A an RTS follows the switch, in B more code does
    rts(select(BANK_A + 0x200, 1))
    rts(log(BANK_B + 0x208, 0xB004))
    # +$300: in A a branch follows the switch
    at = select(BANK_A + 0x300, 1)
    _asm(p, at, 0x6006)                                     # BRA.S +$310
    rts(BANK_A + 0x310)
    rts(log(BANK_B + 0x308, 0xB005))
    # +$400: the switch is made by a callee in the fixed program, the return lands in the window
    rts(log(call(BANK_A + 0x400, 0x720), 0xDEAD))
    rts(log(BANK_B + 0x406, 0xB006))
    at = _asm(p, 0x720, 0x4A43, 0x6708)                     # TST.W D3; BEQ.S to the RTS
    rts(select(at, 1))
    return p, passed


def build_neogeo_banks(out):
    p, _ = neogeo_banks_program()
    save_neogeo(os.path.join(out, "fix_ng_banks.zip"), p)


def save_neogeo(path, p):
    swapped = bytearray(len(p))
    swapped[0::2], swapped[1::2] = p[1::2], p[0::2]
    m = bytearray(0x8000)
    m[0:3] = bytes.fromhex("c3 00 00")                      # Z80: JP $
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("banks-p1.bin", bytes(swapped[:0x100000]))
        z.writestr("banks-p2.bin", bytes(swapped[0x100000:]))
        z.writestr("banks-m1.bin", bytes(m))
    print("wrote", path)
