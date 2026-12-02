import os
import struct
import sys

from .common import *  # noqa: F401,F403

def build_z80_family(out):
    # one Z80 branch program per Sega/MSX target: ld a,(RAM) / or a / jr z (both sides) /
    # out (VDP data) / idle loop. SMS, Game Gear and SG-1000 start at $0000, MSX at the
    # INIT of an "AB" cartridge header ($4000).
    prog = bytes([0x3A, 0x00, 0xC0, 0xB7, 0x28, 0x04, 0x06, 0x01, 0x18, 0x02, 0x06, 0x02,
                  0x78, 0xD3, 0xBE, 0x18, 0xFE])
    for ext in ("sms", "gg", "sg"):
        z = bytearray([0xFF]) * 0x8000
        z[0:len(prog)] = prog
        with open(os.path.join(out, "fix_z80_branch." + ext), "wb") as f:
            f.write(z)
    # two conditional sites forking to the same target with the same RAM: technique 8
    # (semantic cells) drops the second forced fork
    zc = bytes.fromhex("cd0800 0000000000 18fe")   # call $0008 ; five nops (never reached) ; jr *
    z = bytearray([0xFF]) * 0x8000
    z[0:len(zc)] = zc
    with open(os.path.join(out, "fix_z80_closure.sms"), "wb") as f:
        f.write(z)
    # C3 register closure: the dispatch is ld hl,($C000) then jp (hl) — the target rides no
    # immediate and no executed pc ring, only the machine's live HL proves it; the seeded walk
    # (get_regs + reg_effect) resolves $0100, the plain closure leaves it unresolved
    rc = bytearray([0xFF]) * 0x8000
    rc[0:len(bytes.fromhex("210001 2200c0 2a00c0 e9"))] = bytes.fromhex("210001 2200c0 2a00c0 e9")
    rc[0x100] = 0x18; rc[0x101] = 0xFE   # jr * : the dispatch target hangs the machine there
    with open(os.path.join(out, "fix_z80_regclosure.sms"), "wb") as f:
        f.write(rc)
    # C3 concrete-stack returns: the seeded walks enter the callee without having pushed its
    # call, so only the machine's SP proves the continuation at $0003 across the two rets
    sr = bytearray([0xFF]) * 0x8000
    sr[0:len(bytes.fromhex("cd2000 18fe"))] = bytes.fromhex("cd2000 18fe")
    sr[0x20:0x28] = bytes.fromhex("3a00c0 b7 c22800 c9 c9".replace(" ", ""))
    with open(os.path.join(out, "fix_z80_stackret.sms"), "wb") as f:
        f.write(sr)
    # "zero data marked code" points 1+3: a ground-truth fixture — the generator states
    # which bytes are code and which are data (truth file beside the ROM).  The call's
    # fall-through runs into a tile dump (ld (bc),a soup): an untrusted walk entry that
    # decodes like data, refused instead of marked (point 3); truth_check.py audits the
    # map against the truth (point 1).
    tr = bytearray([0xFF]) * 0x8000
    tr[0:0x05] = bytes.fromhex("3e01 cd2000")   # ld a,1 ; call $0020
    tr[0x05:0x15] = bytes([0x02]) * 16          # tile dump: repeated ld (bc),a (the callee never returns, this is data)
    tr[0x20:0x22] = bytes.fromhex("18fe")       # callee: jr * (hangs, so the soup is never executed)
    with open(os.path.join(out, "fix_z80_truth.sms"), "wb") as f:
        f.write(tr)
    with open(os.path.join(out, "fix_z80_truth.truth"), "w") as f:
        f.write("# ground truth of fix_z80_truth.sms (rom offsets, inclusive)\n"
                "# c = code, d = data — written by build_fixtures.py, the generator's own knowledge\n"
                "0000-0004 c\n"
                "0005-001f d\n"
                "0020-0021 c\n"
                "0022-7fff d\n")
    # C4 copy-table siblings: ld hl,($0040) reads the first word of a pointer table, a ld/inc loop copies 16 bytes from it;
    # the other two entries point at same-length siblings nothing touches
    sb = bytearray([(i * 7 + 3) & 0xFF if i % 5 else 0x55 for i in range(0x8000)])
    code = bytes.fromhex("2a4000 1100c0 0610 7e 12 23 13 10fa 18fe")
    sb[0:len(code)] = code
    sb[0x3E:0x4A] = bytes.fromhex("ffff000120014001ffff")   # table bounded by words that resolve nowhere in the ROM
    sb[0x40:0x46] = bytes.fromhex("000120014001")
    with open(os.path.join(out, "fix_z80_siblings.sms"), "wb") as f:
        f.write(sb)
    # C4 jump table: only entry 0 is read and jumped to; entries 1 and 2 point at code reached by calls, so the word run
    # around the read cells resolves to executed code on both sides
    jt = bytearray([(i * 7 + 3) & 0xFF if i % 5 else 0x55 for i in range(0x8000)])
    code = bytes.fromhex("cd1001 cd2001 214000 5e 23 56 eb e9")
    jt[0:len(code)] = code
    jt[0x3E:0x48] = bytes.fromhex("ffff000110012001ffff")
    jt[0x40:0x46] = bytes.fromhex("000110012001")
    jt[0x100:0x102] = bytes.fromhex("18fe"); jt[0x110] = 0xC9; jt[0x120] = 0xC9
    with open(os.path.join(out, "fix_z80_jumptable.sms"), "wb") as f:
        f.write(jt)
    # P4: the dispatch is `ld ix,nn` ... `jp (ix)` — the closure follows the table behind the
    # IX load (prefix-aware backward scan), not only `jp (hl)`.  The C3 regwalk cannot resolve
    # it (`ld ix,($C000)` kills IX), so only the table walk proves the never-executed entries.
    it = bytearray([0xFF]) * 0x8000
    code = bytes.fromhex("dd214001" "dd7e00" "3200c0" "dd7e01" "3201c0" "dd2a00c0" "dde9")
    it[0:len(code)] = code
    it[0x110] = 0x18; it[0x111] = 0xFE   # jr * : the dispatch target hangs the machine there
    it[0x120] = 0xC9; it[0x130] = 0xC9   # table-only targets (never executed)
    it[0x140:0x148] = bytes.fromhex("1001" "2001" "3001" "0000")
    with open(os.path.join(out, "fix_z80_ixtable.sms"), "wb") as f:
        f.write(it)
    cells = bytes([0xB7, 0x20, 0x06, 0x20, 0x04, 0, 0, 0, 0, 0x18, 0xFE])
    z = bytearray([0xFF]) * 0x8000
    z[0:len(cells)] = cells
    with open(os.path.join(out, "fix_z80_cells.sms"), "wb") as f:
        f.write(z)
    # save-signature check: ld a,($C100) / cp $AA / jr nz (technique 3: a valid save flips it)
    sv = bytearray([0xFF]) * 0x8000
    code = bytes([0x3A, 0x00, 0xC1, 0xFE, 0xAA, 0x20, 0x04, 0x3E, 0x01, 0x18, 0x02, 0x3E, 0x02, 0x18, 0xFE])
    sv[0:len(code)] = code
    with open(os.path.join(out, "fix_z80_save.sms"), "wb") as f:
        f.write(sv)
    # volatile byte: loop reads ($C200) twice around an inc, then tests it (technique 4)
    rg = bytearray([0xFF]) * 0x8000
    code = bytes([0x3A,0x00,0xC2, 0xEE,0x55, 0x32,0x00,0xC2, 0xFE,0xAA, 0x28,0x02, 0x18,0xF2, 0x3E,0x01, 0x18,0xFE])
    rg[0:len(code)] = code
    with open(os.path.join(out, "fix_z80_rng.sms"), "wb") as f:
        f.write(rg)
    # table read indexed by a RAM byte (technique 7): only index 3 reaches the cp $03 match
    ix = bytearray([0xFF]) * 0x8000
    code = bytes([0x3A,0x00,0xC3, 0x5F, 0x16,0x00, 0x21,0x20,0x00, 0x19, 0x7E, 0xFE,0x03, 0x28,0x04, 0x3E,0x01, 0x18,0xFE, 0x3E,0x02, 0x18,0xFE])
    ix[0:len(code)] = code
    ix[0x20:0x30] = bytes([0,0,0,3] + [0] * 12)
    with open(os.path.join(out, "fix_z80_index.sms"), "wb") as f:
        f.write(ix)
    # arithmetic on a RAM byte (technique 1): ld a,($C400) / sub 7 / and $0F / jr z; only RAM = 7 takes the jr
    sv1 = bytearray([0xFF]) * 0x8000
    code = bytes([0x3A,0x00,0xC4, 0xD6,0x07, 0xE6,0x0F, 0x28,0x04, 0x3E,0x01, 0x18,0x02, 0x3E,0x02, 0x18,0xFE])
    sv1[0:len(code)] = code
    with open(os.path.join(out, "fix_z80_solve.sms"), "wb") as f:
        f.write(sv1)
    # B2: ld a,($C400) / add a,a / add a,a / cp $DC / jr z: only RAM = $37 (or $77, $B7, $F7) takes the jr, and no
    # immediate of the window (+-1, 0, 1, $FF, powers of two) is such a value: the 256-value fallback proves it
    s2 = bytearray([0xFF]) * 0x8000
    code = bytes([0x3A,0x00,0xC4, 0x87, 0x87, 0xFE,0xDC, 0x28,0x04, 0x3E,0x01, 0x18,0x02, 0x3E,0x02, 0x18,0xFE])
    s2[0:len(code)] = code
    with open(os.path.join(out, "fix_z80_solve256.sms"), "wb") as f:
        f.write(s2)
    # HALT then idle; NMI handler at $66 (the SMS Pause button): needs the Pause NMI probe
    nm = bytearray([0xFF]) * 0x8000
    nm[0:3] = bytes([0x76, 0x18, 0xFD])
    nm[0x66:0x6B] = bytes([0x3E, 0x77, 0x32, 0x00, 0xC0]); nm[0x6B:0x6D] = bytes([0xED, 0x45])
    with open(os.path.join(out, "fix_z80_pause.sms"), "wb") as f:
        f.write(nm)
    # pad poll: in a,($DC) / bit 4,a (button 1) / jr z; both outcomes need a pad probe
    pad = bytearray([0xFF]) * 0x8000
    code = bytes([0xDB, 0xDC, 0xCB, 0x67, 0x28, 0x04, 0x3E, 0x01, 0x18, 0x02, 0x3E, 0x02, 0x18, 0xFE])
    pad[0:len(code)] = code
    with open(os.path.join(out, "fix_z80_pad.sms"), "wb") as f:
        f.write(pad)
    # padding ramp: jp $0100 lands in 256 bytes of $FF; every rst $38 returns ($38: ret) into the
    # next $FF until the jr * at $0200.  The ramp is executed by a natural path but is filler:
    # the kernel keeps $0100 (the byte the jp lands on, an entry), leaves the 255 bytes reached
    # from the ramp byte before unmarked (pad_unmarked) and still reaches $0200
    rp = bytearray([0xFF]) * 0x8000
    rp[0:6] = bytes.fromhex("31f0df c30001".replace(" ", ""))
    rp[0x38] = 0xC9
    rp[0x200:0x202] = bytes.fromhex("18fe")
    with open(os.path.join(out, "fix_z80_ramp.sms"), "wb") as f:
        f.write(rp)
    # IM 1 vblank interrupt: VDP reg1 enables the frame IRQ, EI, idle; handler at $38 (IRQ fork)
    irq = bytearray([0xFF]) * 0x8000
    boot = bytes([0x31, 0xF0, 0xDF, 0x3E, 0x20, 0xD3, 0xBF, 0x3E, 0x81, 0xD3, 0xBF,
                  0xED, 0x56, 0xFB, 0x18, 0xFE])
    irq[0:len(boot)] = boot
    irq[0x38:0x38 + 8] = bytes([0x3E, 0x55, 0x32, 0x00, 0xC0, 0xFB, 0xED, 0x4D])
    with open(os.path.join(out, "fix_z80_irq.sms"), "wb") as f:
        f.write(irq)
    # a 32-byte ROM stream expanded 1:2 into RAM: technique 6 (decompressor detection)
    dec = bytes([0x21, 0x00, 0x01, 0x11, 0x00, 0xC0, 0x06, 0x20,
                 0x7E, 0x23, 0x12, 0x13, 0x12, 0x13, 0x10, 0xF8, 0x18, 0xFE])
    z = bytearray([0xFF]) * 0x8000
    z[0:len(dec)] = dec
    z[0x100:0x120] = bytes(range(1, 33))
    with open(os.path.join(out, "fix_z80_decomp.sms"), "wb") as f:
        f.write(z)
    m = bytearray([0xFF]) * 0x8000
    m[0:2] = b"AB"
    m[2:4] = (0x4010).to_bytes(2, "little")
    m[4:16] = bytes(12)
    m[0x10:0x10 + len(prog)] = prog
    with open(os.path.join(out, "fix_z80_branch.msx"), "wb") as f:
        f.write(m)
    # MSX: V9938 palette ($9A) and indirect register ($9B) writes
    m = bytearray([0xFF]) * 0x8000
    m[0:2] = b"AB"
    m[2:4] = (0x4010).to_bytes(2, "little")
    m[4:16] = bytes(12)
    m[0x10:0x18] = bytes([0x3E, 0x0F, 0xD3, 0x9A, 0xD3, 0x9B, 0x18, 0xFE])
    with open(os.path.join(out, "fix_msx_v9938.msx"), "wb") as f:
        f.write(m)
    # C3 port_effect: an OUT to the primary slot select ($A8) can hide the stack RAM, so the
    # walk discards its ghost returns before the callee's ret; the VDP write ($99) is harmless
    # and its callee's return is still followed
    m = bytearray([0xFF]) * 0x8000
    m[0:2] = b"AB"
    m[2:4] = (0x4010).to_bytes(2, "little")
    m[4:16] = bytes(12)
    m[0x10:0x19] = bytes([
        0xCD, 0x50, 0x40,   # $4010: call $4050 (harmless OUT inside)
        0xCD, 0x30, 0x40,   # $4013: call $4030 (memory-control OUT inside)
        0x18, 0xFE,         # $4016: jr * (hangs)
        0x00,               # $4018
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00])
    m[0x30:0x36] = bytes([0x3E, 0x01,   # $4030: ld a,1
                          0xD3, 0xA8,   # out ($A8),a — primary slot select: the walk's returns die here
                          0xC9])        # $4032: ret (never followed)
    m[0x50:0x56] = bytes([0x3E, 0x02,   # $4050: ld a,2
                          0xD3, 0x99,   # out ($99),a — VDP control: harmless
                          0xC9])        # $4052: ret (followed)
    with open(os.path.join(out, "fix_msx_portout.msx"), "wb") as f:
        f.write(m)
