import os
import struct
import sys

from .common import *  # noqa: F401,F403

def build(out):
    # Alternate 20 and 24. Only a synthetic index can reach entries 21..23.
    g = rom()
    w(g, 0x100, 0xc3, 0x50, 0x01)
    w(g, 0x150, *bytes.fromhex("3e 14 ea 00 c0 fa 00 c0 5f 16 00 21 00 40 19 7e "
                               "fe 03 ca 80 01 fa 00 c0 ee 0c ea 00 c0 c3 55 01"))
    w(g, 0x180, 0xc3, 0x65, 0x01)  # Only entry 22 takes this branch.
    w(g, 0x4014, 1, 2, 3, 4, 5)
    save(out, "fix_index_domain", g)

    # Conditional stack transfers: the alternative CALL must push its real
    # return address, and the alternative RET must pop it from the stack.
    for name, sequence in (
        ("call", bytes.fromhex("af c4 8001 c3 9001")),
        ("ret", bytes.fromhex("cd 8001 c3 9001")),
    ):
        g = rom()
        w(g, 0x100, 0xc3, 0x50, 0x01)
        g[0x150:0x150 + len(sequence)] = sequence
        w(g, 0x180, *(bytes.fromhex("04 c9") if name == "call" else bytes.fromhex("af c0 c3 a0 01")))
        w(g, 0x190, 0x18, 0xfe)
        w(g, 0x1a0, 0x18, 0xfe)
        save(out, "fix_condstack_" + name, g)
        z = bytearray([0xff]) * 0x8000
        w(z, 0, 0xc3, 0x50, 0x01)
        z[0x150:0x150 + len(sequence)] = sequence
        w(z, 0x180, *(bytes.fromhex("04 c9") if name == "call" else bytes.fromhex("af c0 c3 a0 01")))
        w(z, 0x190, 0x18, 0xfe)
        w(z, 0x1a0, 0x18, 0xfe)
        with open(os.path.join(out, "fix_condstack_" + name + ".sms"), "wb") as f:
            f.write(z)
    g = rom()
    w(g, 0x100, 0xc3, 0x50, 0x01)
    # Visit the same non-taken CALL twice before any pending fork is run.
    w(g, 0x150, *bytes.fromhex("06 02 af c4 80 01 05 20 f9 18 fe"))
    w(g, 0x180, 0x04, 0xc9)
    save(out, "fix_condstack_deferred", g)
    g = rom()
    w(g, 0x100, 0xc3, 0x50, 0x01)
    w(g, 0x150, *bytes.fromhex("21 00 40 7e ea 00 c0 00 00 00 00 00 3e c9 ea 00 c0 c3 00 c0"))
    w(g, 0x4000, 0x00)
    save(out, "fix_wram_overwrite", g)
    # A fork created before a copy must not inherit the other path's source.
    g = rom()
    w(g, 0x100, 0xc3, 0x50, 0x01)
    w(g, 0x150, *bytes.fromhex("af 20 1d fa 00 40 ea 00 c0 c3 90 01"))
    w(g, 0x170, 0xc3, 0x00, 0xc0)
    w(g, 0x190, 0x18, 0xfe)
    w(g, 0x4000, 0xc9)
    save(out, "fix_wram_fork_source", g)
    # Ambiguous Sega image: Codemasters signature, code that banks slot zero.
    z80 = bytearray([0xff]) * 0x10000
    w(z80, 0, 0xc3, 0x00, 0x01)
    w(z80, 0x100, 0x3e, 2, 0x32, 0, 0, 0x76)
    w(z80, 0x8105, 0x21, 0xcd, 0xab, 0x76)
    w(z80, 0x7fe6, 1, 0, 0xff, 0xff)
    with open(os.path.join(out, "fix_sega_mapper.sms"), "wb") as f:
        f.write(z80)

    # SMS: YM2413 writes (key-on register $20, instrument register $30, rhythm $0E)
    z80 = bytearray([0xff]) * 0x8000
    w(z80, 0, 0xc3, 0x00, 0x01)
    w(z80, 0x100, 0x3e, 0x20, 0xd3, 0xf0, 0x3e, 0x10, 0xd3, 0xf1,
      0x3e, 0x30, 0xd3, 0xf0, 0xd3, 0xf1, 0x3e, 0x0e, 0xd3, 0xf0, 0xd3, 0xf1, 0x76)
    with open(os.path.join(out, "fix_sms_ym2413.sms"), "wb") as f:
        f.write(z80)

    # SMS: a routine in ROM ($0200) copied verbatim to RAM ($C000) then called (rtcode ROM source)
    z80 = bytearray([0xff]) * 0x8000
    w(z80, 0, 0xc3, 0x00, 0x01)                   # jp $0100
    w(z80, 0x100, 0x21, 0x00, 0x02, 0x11, 0x00, 0xc0, 0x06, 0x03)   # ld hl,$0200; ld de,$c000; ld b,3
    w(z80, 0x108, 0x7e, 0x12, 0x23, 0x13, 0x05, 0x20, 0xf9)          # loop: ld a,(hl); ld (de),a; inc hl; inc de; dec b; jr nz
    w(z80, 0x10f, 0xcd, 0x00, 0xc0, 0x76)                            # call $c000; halt
    w(z80, 0x200, 0x3e, 0x42, 0xc9)                                  # ld a,$42; ret
    with open(os.path.join(out, "fix_sms_ramsrc.sms"), "wb") as f:
        f.write(z80)

    # --- branch: cp/jr z with both sides + copy loop -------------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)          # nop; jp $0150
    w(r, 0x150, 0x3E, 0x01)                      # ld a,1
    w(r, 0x152, 0xFE, 0x01)                      # cp 1
    w(r, 0x154, 0x28, 0x06)                      # jr z,$015c
    w(r, 0x156, 0x06, 0x02)                      # ld b,2   (not-taken side)
    w(r, 0x158, 0x18, 0x0A)                      # jr $0164
    w(r, 0x15C, 0xCD, 0x80, 0x01)                # call $0180 (copy loop)
    w(r, 0x15F, 0x18, 0x03)                      # jr $0164
    w(r, 0x164, 0x76)                            # halt
    w(r, 0x180, 0x21, 0x00, 0x03)                # ld hl,$0300 (rom data)
    w(r, 0x183, 0x11, 0x00, 0x80)                # ld de,$8000 (vram)
    w(r, 0x186, 0x0E, 0x10)                      # ld c,16
    w(r, 0x188, 0x7E, 0x12, 0x23, 0x13, 0x0D, 0x20, 0xF9)  # loop: ld a,(hl); ld (de),a; inc hl; inc de; dec c; jr nz
    w(r, 0x18F, 0xC9)                            # ret
    w(r, 0x40, 0xD9)                             # reti
    w(r, 0x300, *range(1, 17))                   # 16 bytes of "tile" data
    save(out, "fix_branch", r)

    # --- streams: a decoder called with HL from a pointer table (S6) ---------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)          # nop; jp $0150
    w(r, 0x150, 0x21, 0x00, 0x03, 0xCD, 0x00, 0x02)   # ld hl,$0300; call $0200
    w(r, 0x156, 0x21, 0x10, 0x03, 0xCD, 0x00, 0x02)   # ld hl,$0310; call $0200
    w(r, 0x15C, 0x76)                            # halt
    w(r, 0x200, 0x2A, 0xB7, 0x20, 0xFC, 0xC9)    # decoder: ld a,(hl+); or a; jr nz,-4; ret
    w(r, 0x300, 1, 2, 3, 0)                      # stream 0 (played)
    w(r, 0x310, 5, 0)                            # stream 1 (played)
    w(r, 0x330, 7, 8, 0)                         # stream 2 (only in the table)
    w(r, 0x400, 0x00, 0x03, 0x10, 0x03, 0x30, 0x03)   # pointer table
    save(out, "fix_streams", r)

    # --- streams across banks: 3-byte (bank, ptr) table, a decoder fed through the banked window (S6)
    r = rom(4, mbc=0x01)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 1, 0xEA, 0x00, 0x20, 0x21, 0x00, 0x40, 0xCD, 0x00, 0x02)   # bank 1; hl=$4000; call
    w(r, 0x15B, 0x3E, 2, 0xEA, 0x00, 0x20, 0x21, 0x10, 0x40, 0xCD, 0x00, 0x02)   # bank 2; hl=$4010; call
    w(r, 0x166, 0x76)
    w(r, 0x200, 0x2A, 0xB7, 0x20, 0xFC, 0xC9)
    w(r, 0x4000, 1, 2, 3, 0)                     # bank 1 stream (played)
    w(r, 0x8010, 5, 0)                           # bank 2 stream (played)
    w(r, 0xC020, 7, 8, 0)                        # bank 3 stream (only in the table)
    w(r, 0x400, 1, 0x00, 0x40, 2, 0x10, 0x40, 3, 0x20, 0x40)   # (bank, ptr) table
    save(out, "fix_streams_bank", r)

    # --- sgb: one MLT_REQ-like command packet written on P1 ($FF00) ---------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)          # nop; jp $0150
    pkt = bytearray(16); pkt[0] = (0x11 << 3) | 1
    seq = [0x00, 0x30]                           # reset pulse, idle
    for i in range(128):
        seq += [0x10 if (pkt[i >> 3] >> (i & 7)) & 1 else 0x20, 0x30]
    seq += [0x20, 0x30]                          # stop bit
    code = bytearray()
    for v in seq:
        code += bytes([0x3E, v, 0xE0, 0x00])     # ld a,v; ldh ($00),a
    code += bytes([0x76])                        # halt
    w(r, 0x150, *code)
    save(out, "fix_sgb", r)

    # --- smc: code built in WRAM, executed, then one of its bytes is rewritten -
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)          # nop; jp $0150
    w(r, 0x150, 0x21, 0x00, 0xC0, 0x36, 0x00, 0x23, 0x36, 0xC9)   # ld hl,$C000; ld (hl),0; inc hl; ld (hl),$C9
    w(r, 0x158, 0xCD, 0x00, 0xC0)                # call $C000 (nop; ret)
    w(r, 0x15B, 0x21, 0x00, 0xC0, 0x36, 0x3C)    # ld hl,$C000; ld (hl),$3C  (rewrites an executed byte)
    w(r, 0x160, 0x76)                            # halt
    save(out, "fix_smc", r)

    # --- mbc5: switch to bank 2, call, switch to bank 3, call ----------------
    r = rom(4, mbc=0x19)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x02)                      # ld a,2
    w(r, 0x152, 0xEA, 0x00, 0x20)                # ld ($2000),a -> bank 2
    w(r, 0x155, 0xCD, 0x00, 0x40)                # call $4000 (bank 2 code)
    w(r, 0x158, 0x3E, 0x03)                      # ld a,3
    w(r, 0x15A, 0xEA, 0x00, 0x20)                # ld ($2000),a -> bank 3
    w(r, 0x15D, 0xCD, 0x00, 0x40)                # call $4000 (bank 3 code)
    w(r, 0x160, 0x76)                            # halt
    # bank 2 code (file offset 2*0x4000): writes a VRAM byte, returns
    w(r, 0x8000, 0x3E, 0x12)                     # ld a,$12
    w(r, 0x8002, 0xEA, 0x00, 0x80)               # ld ($8000),a
    w(r, 0x8005, 0xC9)                           # ret
    # bank 3 code (file offset 3*0x4000): writes another VRAM byte, returns
    w(r, 0xC000, 0x3E, 0x34)                     # ld a,$34
    w(r, 0xC002, 0xEA, 0x01, 0x80)               # ld ($8001),a
    w(r, 0xC005, 0xC9)                           # ret
    save(out, "fix_mbc5", r)

    # --- mbc_fork (B7): the game maps bank 1 and calls it; banks 2 and 3 hold code nothing selects ----------
    r = rom(4, mbc=0x19)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01)                      # ld a,1
    w(r, 0x152, 0xEA, 0x00, 0x20)                # ld ($2000),a -> bank 1
    w(r, 0x155, 0xCD, 0x00, 0x40)                # call $4000 (whichever bank is mapped)
    w(r, 0x158, 0x76)                            # halt
    for b, v in ((1, 0x05), (2, 0x12), (3, 0x34)):
        w(r, b * 0x4000, 0x3E, v)                # ld a,v
        w(r, b * 0x4000 + 2, 0xEA, b, 0x80)      # ld ($8000+b),a
        w(r, b * 0x4000 + 5, 0xC9)               # ret
    save(out, "fix_mbc_fork", r)

    # --- gb_gap (B8): a routine nothing calls (speculative), illegal-opcode data and 00 padding (witnesses) ----
    r = rom(2, mbc=0x00)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xC3, 0x50, 0x01)                            # halt
    w(r, 0x68, 0x76)                             # halt: the vector NOP slides stop here
    w(r, 0x200, 0x3E, 0x01, 0xEA, 0x00, 0x80, 0x3E, 0x02, 0xC9)   # ld a,1 ; ld ($8000),a ; ld a,2 ; ret
    w(r, 0x300, 0xD3, 0xDB, 0xDD, 0xE3, 0xE4, 0xEB, 0xEC, 0xED)   # undefined opcodes: data
    save(out, "fix_gb_gap", r)

    # --- gb_ref (B9): a 2-instruction routine nothing calls, whose address an executed `ld hl,nn` designates ---
    r = rom(2, mbc=0x00)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x00, 0x04, 0xC3, 0x53, 0x01)   # ld hl,$0400 ; jp $0153
    w(r, 0x68, 0x76)
    w(r, 0x400, 0x3E, 0x07, 0xC9)                      # ld a,7 ; ret
    w(r, 0x40, 0x3E, 0x09, 0xC9)                       # a real VBlank handler: a non-padding vector
    save(out, "fix_gb_ref", r)

    # --- gb_inline (A13): `call` followed by inline data the callee reads; the fall-through is not code ---
    r = rom(2, mbc=0x00)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xCD, 0x00, 0x02)                       # call $0200
    w(r, 0x153, 0x3E, 0x01, 0xC9)                       # inline data (looks like ld a,1 ; ret)
    w(r, 0x156, 0x76)                                   # halt: where the callee resumes
    w(r, 0x200, 0xE1, 0x7E, 0x23, 0x23, 0x23, 0xE9)     # pop hl ; ld a,(hl) ; inc hl x3 ; jp hl
    w(r, 0x68, 0x76)
    save(out, "fix_gb_inline", r)

    # --- mbc1m1: MBC1 mode 1 remaps the ROM0 window ($0000-$3FFF) --------------
    # 1 MiB (64 banks).  Mode 1 + upper register 1 makes the window show bank
    # $20 while the code runs there: the instruction after the switch lives in
    # bank $20 at the same address.
    r = rom(64, mbc=0x01)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01)                      # ld a,1
    w(r, 0x152, 0xEA, 0x00, 0x60)                # ld ($6000),a -> mode 1
    w(r, 0x155, 0xEA, 0x00, 0x40)                # ld ($4000),a -> upper=1: window shows bank $20
    w(r, 0x158, 0x3E, 0x56)                      # (bank 0 copy, never reached once switched)
    w(r, 0x20 * 0x4000 + 0x158, 0x3E, 0x78)      # bank $20: ld a,$78
    w(r, 0x20 * 0x4000 + 0x15A, 0xEA, 0x02, 0x80) # ld ($8002),a
    w(r, 0x20 * 0x4000 + 0x15D, 0x76)            # halt
    save(out, "fix_mbc1m1", r)

    # --- closure: code the budget never reaches, found by direct flow ---------
    r = rom(4, mbc=0x19)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x02)                      # ld a,2
    w(r, 0x152, 0xEA, 0x00, 0x20)                # ld ($2000),a -> bank 2
    w(r, 0x155, 0xCD, 0x00, 0x40)                # call $4000
    w(r, 0x158, 0xC3, 0x30, 0x40)                # jp $4030 (bank 2, cross-bank edge)
    w(r, 0x8000, 0x3E, 0x01)                     # $4000 ld a,1
    w(r, 0x8002, 0xFE, 0x01)                     # cp 1
    w(r, 0x8004, 0x28, 0x03)                     # jr z,$4009
    w(r, 0x8006, 0x06, 0x02)                     # ld b,2   (not-taken side)
    w(r, 0x8008, 0xC9)                           # ret
    w(r, 0x8009, 0x0E, 0x03)                     # ld c,3
    w(r, 0x800B, 0xCD, 0x20, 0x40)               # call $4020
    w(r, 0x800E, 0xC9)                           # ret
    w(r, 0x8020, 0x3E, 0x55)                     # ld a,$55
    w(r, 0x8022, 0xEA, 0x00, 0x80)               # ld ($8000),a
    w(r, 0x8025, 0xC9)                           # ret
    w(r, 0x8030, 0x3E, 0x09)                     # $4030 ld a,9
    w(r, 0x8032, 0xC9)                           # ret
    save(out, "fix_closure", r)

    # --- keyirq: IE arms only the joypad IRQ; the explorer must simulate
    # key presses, nothing else can raise IF bit 4 --------------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x10)                      # ld a,$10 (joypad bit)
    w(r, 0x152, 0xEA, 0xFF, 0xFF)                # ld ($FFFF),a -> IE = joypad
    w(r, 0x155, 0x76)                            # halt (IME 0: nothing dispatches)
    save(out, "fix_keyirq", r)

    # --- p1poll: keys read straight out of $FF00 (polling, no IRQ); the
    # explorer must fork on the read and press each key ---------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x20)                      # ld a,$20 (select button keys)
    w(r, 0x152, 0xE0, 0x00)                      # ldh ($00),a  P1 select
    w(r, 0x154, 0xF0, 0x00)                      # ldh a,($00)  poll P1
    w(r, 0x156, 0xE6, 0x08)                      # and $08      Start pressed? (0 = yes)
    w(r, 0x158, 0xCA, 0x70, 0x01)                # jp z,$170    (only with the fork)
    w(r, 0x15B, 0x18, 0xFE)                      # jr -2: poll again (natural path)
    w(r, 0x170, 0x3E, 0x99)                      # ld a,$99
    w(r, 0x172, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x175, 0x76)                            # halt
    save(out, "fix_p1poll", r)

    # --- p1afc: P1 polled through `ld a,(C)` with C=$00 -----------------------
    # SM83 `ld a,(C)` reads $FF00+C: C=$00 addresses P1 ($FF00) and the
    # explorer must fork per key exactly like the `ldh a,($00)` variant.
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x20)                      # ld a,$20 (select button keys)
    w(r, 0x152, 0xE0, 0x00)                      # ldh ($00),a  P1 select
    w(r, 0x154, 0x0E, 0x00)                      # ld c,$00  -> $FF00+C = $FF00 (P1)
    w(r, 0x156, 0xF2)                            # ld a,(C)  poll P1
    w(r, 0x157, 0xE6, 0x08)                      # and $08   Start pressed? (0 = yes)
    w(r, 0x159, 0x28, 0x1A)                      # jr z,$175 (only with the fork)
    w(r, 0x15B, 0x18, 0xFE)                      # jr -2: poll again (natural path)
    w(r, 0x175, 0x3E, 0x99)                      # ld a,$99
    w(r, 0x177, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x17A, 0x76)                            # halt
    save(out, "fix_p1afc", r)

    # --- p1afcneg: `ld a,(C)` with C=$FF reads $FFFF (IE), not P1 -------------
    # The negative witness: the P1 probe must stay silent here, and the IE
    # value must drive the branch naturally (IE = $01: bit 3 clear -> the
    # `and $08` zeroes A; a P1 read with no keys held would give a low nibble
    # of 1s and the branch would not go).
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01)                      # ld a,$01 (vblank IRQ bit)
    w(r, 0x152, 0xE0, 0xFF)                      # ldh ($FF),a  IE = $01 (IME 0: no dispatch)
    w(r, 0x154, 0x0E, 0xFF)                      # ld c,$FF  -> $FF00+C = $FFFF (IE)
    w(r, 0x156, 0xF2)                            # ld a,(C)  reads IE, not P1
    w(r, 0x157, 0xE6, 0x08)                      # and $08 -> 0 (IE bit 3 clear)
    w(r, 0x159, 0x28, 0x1A)                      # jr z,$175 taken naturally on the IE value
    w(r, 0x15B, 0x18, 0xFE)                      # jr -2 (never run: the taken side returns)
    w(r, 0x175, 0x3E, 0x99)                      # ld a,$99
    w(r, 0x177, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x17A, 0x76)                            # halt
    save(out, "fix_p1afcneg", r)

    # --- verdict_nat: straight-line code reached by the reset flow -----------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x42)                      # ld a,$42
    w(r, 0x152, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x155, 0x76)                            # halt
    save(out, "fix_verdict_nat", r)

    # --- verdict_forced: a block only the branch fork of the flow runs -------
    # natural path takes the jr z; the not-taken side trampolines to a block
    # kept away from the natural run (a contiguous block would merge into the
    # natural section), reached only by the fork, from the real flow
    # (from_reset ancestry)
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01)                      # ld a,$01
    w(r, 0x152, 0xFE, 0x01)                      # cp $01 -> Z set
    w(r, 0x154, 0x28, 0x02)                      # jr z,$158 (taken naturally)
    w(r, 0x156, 0x18, 0x05)                      # jr $15D (fork-only trampoline)
    w(r, 0x158, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x15B, 0x76)                            # halt (natural end)
    w(r, 0x15D, 0x3E, 0x99)                      # ld a,$99 (fork-only block)
    w(r, 0x15F, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x162, 0x76)                            # halt
    save(out, "fix_verdict_forced", r)

    # --- verdict_spec: a handler only a pointer-table word points at ---------
    # nothing calls it: the reset flow halts; the pointer scan seeds $0200,
    # so the section's every hit descends from a synthetic seed
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x76)                            # halt
    w(r, 0x200, 0x3E, 0x99)                      # ld a,$99
    w(r, 0x202, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x205, 0x76)                            # halt
    w(r, 0x300, 0x00, 0x02)                      # pointer word $0200 (no caller)
    save(out, "fix_verdict_spec", r)

    # --- verdict_mix: the same section seeded AND fork-reachable -------------
    # the branch fork of the real flow forces the taken side, the pointer
    # table seeds the same handler: the flow fork outranks the seed (forced)
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x00)                      # ld a,$00
    w(r, 0x152, 0xFE, 0x01)                      # cp $01 -> Z clear (never taken naturally)
    w(r, 0x154, 0x28, 0x03)                      # jr z,$159 (taken by the fork only)
    w(r, 0x156, 0x76)                            # halt (natural end)
    w(r, 0x159, 0x3E, 0x99)                      # ld a,$99
    w(r, 0x15B, 0xEA, 0x00, 0x80)                # ld ($8000),a
    w(r, 0x15E, 0x76)                            # halt
    w(r, 0x300, 0x59, 0x01)                      # pointer word $0159
    save(out, "fix_verdict_mix", r)

    # --- dma: OAM DMA from ROM source ----------------------------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x30)                      # ld a,$30 -> source page $3000
    w(r, 0x152, 0xE0, 0x46)                      # ldh ($46),a  (OAM DMA)
    w(r, 0x154, 0x76)                            # halt
    w(r, 0x3000, *([0xAA] * 0xA0))               # 160 bytes of sprite data
    save(out, "fix_dma", r)

    # --- irq: IE/IF set by hand, EI, then the handler via IRQ fork -----------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01)                      # ld a,1
    w(r, 0x152, 0xE0, 0xFF)                      # ldh ($FF),a  IE = vblank
    w(r, 0x154, 0xE0, 0x0F)                      # ldh ($0F),a  IF = vblank pending
    w(r, 0x156, 0xFB)                            # ei
    w(r, 0x157, 0x00)                            # nop (ime effective here)
    w(r, 0x158, 0x76)                            # halt
    w(r, 0x40, 0x3E, 0x77, 0xEA, 0x00, 0x80, 0xD9)  # ld a,$77; ld ($8000),a; reti
    save(out, "fix_irq", r)

    # --- jumptable: jp hl through a table, both handlers ---------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x05)                      # ld a,5
    w(r, 0x152, 0xFE, 0x05)                      # cp 5
    w(r, 0x154, 0x28, 0x03)                      # jr z,$0159
    w(r, 0x156, 0x21, 0x10, 0x02)                # ld hl,$0210 (handler B)
    w(r, 0x159, 0x21, 0x20, 0x02)                # ld hl,$0220 (handler A)
    w(r, 0x15C, 0xE9)                            # jp hl
    w(r, 0x210, 0x3E, 0x11, 0xEA, 0x00, 0x80, 0x76)  # handler B: vram $11, halt
    # handler A: walks the pointer table at $0230, then jp hl -> handler C
    w(r, 0x220, 0x21, 0x30, 0x02)                # ld hl,$0230
    w(r, 0x223, 0x7E)                            # ld a,(hl)   a = low byte
    w(r, 0x224, 0x23)                            # inc hl
    w(r, 0x225, 0x66)                            # ld h,(hl)   h = high byte
    w(r, 0x226, 0x6F)                            # ld l,a      hl = pointer
    w(r, 0x227, 0xE9)                            # jp hl
    w(r, 0x230, 0x40, 0x02)                      # pointer -> $0240
    w(r, 0x240, 0x3E, 0x33, 0xEA, 0x00, 0x80, 0x76)  # handler C: vram $33, halt
    save(out, "fix_jumptable", r)

    # --- dispatch: indexed jp hl, three table entries, one taken ---------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x11, 0x02, 0x00)                # ld de,2  (index 1, entry two)
    w(r, 0x153, 0x21, 0x30, 0x02)                # ld hl,$0230
    w(r, 0x156, 0x19)                            # add hl,de
    w(r, 0x157, 0x2A)                            # ld a,(hl+)
    w(r, 0x158, 0x66)                            # ld h,(hl)
    w(r, 0x159, 0x6F)                            # ld l,a
    w(r, 0x15A, 0xE9)                            # jp hl
    w(r, 0x230, 0x50, 0x02, 0x60, 0x02, 0x70, 0x02)   # table: $0250 $0260 $0270
    w(r, 0x250, 0x3E, 0x01, 0x76)                # entry 0 (never taken)
    w(r, 0x260, 0x3E, 0x02, 0x76)                # entry 1 (taken)
    w(r, 0x270, 0x3E, 0x03, 0x76)                # entry 2 (never taken)
    save(out, "fix_dispatch", r)

    # --- dispatch3: indexed jp hl through a stride-3 table (addr, addr, bank);
    # the taken entry lives in bank 1: only the stride-3 proof reaches it ------
    r = rom(2, mbc=0x19)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01, 0xEA, 0x00, 0x20)    # ld a,1; ld ($2000),a  (bank 1 in)
    w(r, 0x155, 0x11, 0x03, 0x00)                # ld de,3  (index 1, stride 3)
    w(r, 0x158, 0x21, 0x30, 0x02)                # ld hl,$0230
    w(r, 0x15B, 0x19)                            # add hl,de
    w(r, 0x15C, 0x2A)                            # ld a,(hl+)
    w(r, 0x15D, 0x66)                            # ld h,(hl)
    w(r, 0x15E, 0x6F)                            # ld l,a
    w(r, 0x15F, 0xE9)                            # jp hl
    # stride-3 table: $0250@0 (ROM0, bank 0), $4250@1 (window, bank 1), $0260@0
    w(r, 0x230, 0x50, 0x02, 0x00, 0x50, 0x42, 0x01, 0x60, 0x02, 0x00)
    w(r, 0x250, 0x3E, 0x01, 0x76)                # entry 0 bank 0 (never taken): ld a,1; halt
    w(r, 0x4250, 0x3E, 0x02, 0xEA, 0x00, 0x80, 0x76)  # entry 1 bank 1 (taken): vram $02, halt
    w(r, 0x260, 0x3E, 0x03, 0x76)                # entry 2 bank 0 (never taken)
    save(out, "fix_dispatch3", r)

    # --- residual: a dispatch whose sibling entry is 60 NOPs (the 48-instruction
    # decode window refuses it, so the table stays unproven); the taken handler
    # ends in an unconditional jp right before the sibling: only the residual
    # targeting (predecessor + forced entry) reaches it --------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x11, 0x00, 0x00)                # ld de,0  (index 0, entry one)
    w(r, 0x153, 0x21, 0x40, 0x02)                # ld hl,$0240
    w(r, 0x156, 0x19)                            # add hl,de
    w(r, 0x157, 0x2A)                            # ld a,(hl+)
    w(r, 0x158, 0x66)                            # ld h,(hl)
    w(r, 0x159, 0x6F)                            # ld l,a
    w(r, 0x15A, 0xE9)                            # jp hl
    w(r, 0x240, 0x50, 0x02, 0x58, 0x02, 0xA0, 0x02, 0xA0, 0x02)  # 4-word table: detected
                                                 # as a pointer table, so the pointer scan
                                                 # evicts its targets (only the residual
                                                 # targeting can reach the sibling)
    w(r, 0x250, 0x3E, 0x01, 0xEA, 0x00, 0x80, 0xC3, 0xA0, 0x02)  # taken: ld a,1; ld ($8000),a; jp $02A0
    w(r, 0x258, *([0x7C, 0x7D, 0x7E, 0x7F] * 15))            # sibling: 60x ld a,h / ld a,l (no transfer in the
                                                 # decode window, not a 00/FF fill, and no uniform
                                                 # word run: no pad or pointer-table inference)
    w(r, 0x294, 0x76)                            # sibling halt
    w(r, 0x2A0, 0x76)                            # taken handler's landing halt
    save(out, "fix_residual", r)

    # --- rstdispatch: rst $28 jump table inline after the call site (SML2 idiom) -----
    r = rom(2)
    w(r, 0x28, 0x87, 0xE1, 0x5F, 0x16, 0x00, 0x19, 0x5E, 0x23, 0x56, 0xD5, 0xE1, 0xE9)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01, 0xEF)                # ld a,1; rst $28
    w(r, 0x153, 0x60, 0x02, 0x70, 0x02, 0x80, 0x02)   # inline table: three entries
    w(r, 0x260, 0x3E, 0x01, 0x76)                # entry 0 (never taken)
    w(r, 0x270, 0x3E, 0x02, 0x76)                # entry 1 (taken)
    w(r, 0x280, 0x3E, 0x03, 0x76)                # entry 2 (never taken)
    save(out, "fix_rstdispatch", r)

    # --- calldispatch: the same inline-table dispatcher reached by a plain `call` --
    r = rom(2)
    w(r, 0x200, 0x87, 0xE1, 0x5F, 0x16, 0x00, 0x19, 0x5E, 0x23, 0x56, 0xD5, 0xE1, 0xE9)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01, 0xCD, 0x00, 0x02)    # ld a,1; call $0200
    w(r, 0x155, 0x60, 0x02, 0x70, 0x02, 0x80, 0x02)
    w(r, 0x260, 0x3E, 0x01, 0x76)
    w(r, 0x270, 0x3E, 0x02, 0x76)
    w(r, 0x280, 0x3E, 0x03, 0x76)
    save(out, "fix_calldispatch", r)

    # --- jtproof: two entries of a table jumped to; the entry between them and the next are proven --
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x26, 0x02, 0x2E, 0x30, 0x2A, 0x66, 0x6F, 0xE9)   # ld h,$02; ld l,$30; ld a,(hl+); ld h,(hl); ld l,a; jp hl
    w(r, 0x230, 0x50, 0x02, 0x60, 0x02, 0x70, 0x02, 0x80, 0x02)
    w(r, 0x250, 0x26, 0x02, 0x2E, 0x34, 0x2A, 0x66, 0x6F, 0xE9)   # entry 0: jump through entry 2
    w(r, 0x260, 0x3E, 0x02, 0x76)                # entry 1 (never taken)
    w(r, 0x270, 0x18, 0xFE)                      # entry 2 (taken)
    w(r, 0x280, 0x3E, 0x04, 0x76)                # entry 3 (never taken)
    save(out, "fix_jtproof", r)

    # --- copytable: a pointer table copied ROM->WRAM, then indexed there ----------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x30, 0x02, 0x11, 0x00, 0xC0, 0x06, 0x06, 0x2A, 0x12, 0x13, 0x05, 0x20, 0xFA)
    w(r, 0x15E, 0x21, 0x00, 0xC0, 0x2A, 0x66, 0x6F, 0xE9)   # ld hl,$C000; ld a,(hl+); ld h,(hl); ld l,a; jp hl
    w(r, 0x230, 0x50, 0x02, 0x60, 0x02, 0x70, 0x02)
    w(r, 0x250, 0x3E, 0x01, 0x76)
    w(r, 0x260, 0x3E, 0x02, 0x76)
    w(r, 0x270, 0x3E, 0x03, 0x76)
    save(out, "fix_copytable", r)

    # --- lywait: wait on LY == $64 (not one of the stock probe values), then code ----
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xF0, 0x44, 0xFE, 0x64, 0x20, 0xFA)   # L: ldh a,($44); cp $64; jr nz,L
    w(r, 0x156, 0x3E, 0x07, 0x76)                     # reached only when LY == $64
    save(out, "fix_lywait", r)

    # --- hlwait: wait on TIMA through ld a,(hl) with HL=$FF05 ----------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x05, 0xFF, 0x7E, 0xFE, 0x37, 0x20, 0xFB)  # ld hl,$FF05; L: ld a,(hl); cp $37; jr nz,L
    w(r, 0x158, 0x3E, 0x08, 0x76)
    save(out, "fix_hlwait", r)

    # --- loop: infinite tight loop -------------------------------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x18, 0xFE)                      # jr -2 (self)
    save(out, "fix_loop", r)

    # --- bankwalk: the not-taken side of a conditional switches bank then jumps into the window (C3 walk-time bank simulation) ----
    r = rom(4, mbc=0x01)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xFA, 0x00, 0xC0, 0xB7, 0x28, 0x08)       # ld a,($C000); or a; jr z,+8 (taken: RAM is zero)
    w(r, 0x156, 0x3E, 0x02, 0xEA, 0x00, 0x20, 0xC3, 0x00, 0x40)   # ld a,2; ld ($2000),a; jp $4000   (never run naturally)
    w(r, 0x15E, 0x3E, 0x01, 0x76)                         # taken side: ld a,1; halt
    w(r, 0x8000, 0x3E, 0x07, 0x76)                        # bank 2 at $4000: ld a,7; halt
    save(out, "fix_bankwalk", r)

    # --- epoch: a main loop whose conditional keeps meeting new RAM contexts (the per-site fork cap, B3 epochs) ----
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x00, 0xC0)                         # ld hl,$C000
    w(r, 0x153, 0x34, 0x7E, 0xE6, 0x0F, 0xFE, 0xF5, 0x20, 0xF8)  # L: inc (hl); ld a,(hl); and $0F; cp $F5 (never equal); jr nz,L
    w(r, 0x15B, 0x3E, 0x09, 0x76)                         # reached only by a forced fork
    save(out, "fix_epoch", r)

    # --- unreach: code, untouched data blob, more code -----------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x99, 0xEA, 0x00, 0x80, 0x76)  # vram $99, halt
    for i in range(0x100):                       # data blob nobody touches
        r[0x200 + i] = (i * 7 + 3) & 0xFF
    w(r, 0x400, 0x3E, 0x88, 0xEA, 0x01, 0x80, 0x76)  # unreachable code
    save(out, "fix_unreach", r)

    # --- bankdata: data read through the MBC5 banked window ------------------
    r = rom(4, mbc=0x19)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x02)                      # ld a,2
    w(r, 0x152, 0xEA, 0x00, 0x20)                # ld ($2000),a -> bank 2
    w(r, 0x155, 0x21, 0x00, 0x40)                # ld hl,$4000 (bank 2 offset 0)
    w(r, 0x158, 0x11, 0x00, 0x80)                # ld de,$8000
    w(r, 0x15B, 0x0E, 0x08)                      # ld c,8
    w(r, 0x15D, 0x7E, 0x12, 0x23, 0x13, 0x0D, 0x20, 0xF9)  # copy loop
    w(r, 0x164, 0x76)                            # halt
    w(r, 0x8000, *range(1, 9))                   # 8 bytes of data in bank 2 (file offset)
    save(out, "fix_bankdata", r)

    # --- lock: a multi-bank witness of the campaign's coverage.  Fourteen doors, two direction presses each (a wrong one
    # restarts the door); each opened door runs the code of its own bank.  The fork explorer opens them early; the
    # rest of the bytes come over the whole campaign. ---
    r = rom(16, mbc=0x19)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    code, labels, jumps = bytearray(), {}, []
    def op(*b):
        code.extend(b)
    def jr(opcode, label):
        op(opcode, 0)
        jumps.append((len(code) - 1, label))
    op(0xAF, 0xEA, 0x00, 0xC0, 0xEA, 0x01, 0xC0, 0xEA, 0x02, 0xC0)   # door, press, previous pad = 0
    labels["loop"] = len(code)
    op(0xF0, 0x44, 0xFE, 0x90)
    jr(0x20, "loop")                                                 # wait for line 144
    op(0x3E, 0x20, 0xE0, 0x00, 0xF0, 0x00, 0xF0, 0x00, 0x2F, 0xE6, 0x0F, 0x47)         # b = directions held
    op(0xFA, 0x02, 0xC0, 0x2F, 0xA0, 0x4F, 0x78, 0xEA, 0x02, 0xC0, 0x79, 0xB7)          # c = newly pressed
    jr(0x28, "done")
    op(0xFA, 0x00, 0xC0, 0xFE, 0x0E)
    jr(0x30, "done")                                                 # every door is open
    op(0x87, 0x5F, 0xFA, 0x01, 0xC0, 0x83, 0x5F, 0x16, 0x00, 0x21, 0x00, 0x03, 0x19, 0x7E, 0xA1)   # the expected one?
    jr(0x28, "reset")
    op(0xFA, 0x01, 0xC0, 0x3C, 0xEA, 0x01, 0xC0, 0xFE, 0x02)
    jr(0x38, "done")
    op(0xAF, 0xEA, 0x01, 0xC0, 0xFA, 0x00, 0xC0, 0x3C, 0xEA, 0x00, 0xC0, 0x3C, 0xEA, 0x00, 0x20, 0xCD, 0x00, 0x40)
    jr(0x18, "done")
    labels["reset"] = len(code)
    op(0xAF, 0xEA, 0x01, 0xC0)
    labels["done"] = len(code)
    op(0xF0, 0x44, 0xFE, 0x90)
    jr(0x28, "done")                                                 # once per frame
    op(0xC3, (0x150 + labels["loop"]) & 0xFF, (0x150 + labels["loop"]) >> 8)
    for at, label in jumps:
        code[at] = (labels[label] - at - 1) & 0xFF
    r[0x150:0x150 + len(code)] = code
    for i in range(28):
        r[0x300 + i] = 1 << ((i * 5 + i // 3) % 4)
    for bank in range(2, 16):
        w(r, bank * 0x4000, *([0x3C] * 96), 0xC9)
    save(out, "fix_gb_lock", r)

    # --- vblank: HALT waits the session clock, VBlank handler, JOYP branch ---
    # The forking explorer cannot press keys: only play sessions take both
    # JOYP branches (worker 0 holds A, worker 1 holds START).
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01)                      # ld a,1
    w(r, 0x152, 0xE0, 0xFF)                      # ldh ($FF),a  IE = vblank
    w(r, 0x154, 0xFB)                            # ei
    w(r, 0x155, 0x00)                            # nop (IME effective here)
    w(r, 0x156, 0x76)                            # main: halt  (session clock wakes it)
    w(r, 0x157, 0x3E, 0x10)                      # ld a,$10    select button keys
    w(r, 0x159, 0xE0, 0x00)                      # ldh ($00),a
    w(r, 0x15B, 0xF0, 0x00)                      # ldh a,($00) read JOYP
    w(r, 0x15D, 0x1F)                            # cpl         active-low -> 1 = pressed
    w(r, 0x15E, 0xE6, 0x01)                      # and $01     A pressed?
    w(r, 0x160, 0xFE, 0x01)                      # cp 1
    w(r, 0x162, 0x20, 0x03)                      # jr nz,+3
    w(r, 0x164, 0xCD, 0x80, 0x01)                # call $0180  path A
    w(r, 0x167, 0xF0, 0x00)                      # ldh a,($00)
    w(r, 0x169, 0x1F)                            # cpl
    w(r, 0x16A, 0xE6, 0x08)                      # and $08     START pressed?
    w(r, 0x16C, 0xFE, 0x08)                      # cp 8
    w(r, 0x16E, 0x20, 0x03)                      # jr nz,+3
    w(r, 0x170, 0xCD, 0xA0, 0x01)                # call $01A0  path B
    w(r, 0x173, 0xC3, 0x56, 0x01)                # jp main
    w(r, 0x40, 0x3E, 0x77, 0xEA, 0x00, 0x80, 0xD9)  # vblank handler: vram $77, reti
    w(r, 0x180, 0x3E, 0xAA, 0xEA, 0x02, 0x80, 0xC9)  # path A: vram $AA
    w(r, 0x1A0, 0x3E, 0xBB, 0xEA, 0x03, 0x80, 0xC9)  # path B: vram $BB
    save(out, "fix_vblank", r)

    # --- copy1: a pure 1:1 ROM->VRAM copy loop (verbatim proof) ---------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x00, 0x40)                # ld hl,$4000 (bank 1 data)
    w(r, 0x153, 0x11, 0x00, 0x80)                # ld de,$8000
    w(r, 0x156, 0x01, 0x00, 0x01)                # ld bc,$0100
    w(r, 0x159, 0x2A)                            # loop: ld a,(hl+)
    w(r, 0x15A, 0x12)                            # ld (de),a
    w(r, 0x15B, 0x13)                            # inc de
    w(r, 0x15C, 0x0B)                            # dec bc
    w(r, 0x15D, 0x78)                            # ld a,b
    w(r, 0x15E, 0xB1)                            # or c
    w(r, 0x15F, 0x20, 0xF8)                      # jr nz,$0159
    w(r, 0x161, 0x76)                            # halt
    for i in range(0x100):                       # the "tile data" in bank 1
        r[0x4000 + i] = (i * 13 + 5) & 0xFF
    save(out, "fix_copy1", r)

    # --- wramexec: a 16-byte routine copied ROM->WRAM, then called there -------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x00, 0x40)                # ld hl,$4000
    w(r, 0x153, 0x11, 0x00, 0xC0)                # ld de,$C000
    w(r, 0x156, 0x01, 0x10, 0x00)                # ld bc,$0010
    w(r, 0x159, 0x2A, 0x12, 0x13, 0x0B, 0x78, 0xB1, 0x20, 0xF8)   # copy loop
    w(r, 0x161, 0xCD, 0x00, 0xC0)                # call $C000 (the copy)
    w(r, 0x164, 0x76)                            # halt
    w(r, 0x4000, 0x3E, 0x42, 0xEA, 0x00, 0xD0, 0xC9)   # ld a,$42 ; ld ($D000),a ; ret
    save(out, "fix_wramexec", r)

    # --- wramgen: the routine is stored XOR $5A and decoded while copied to WRAM:
    # no verbatim ROM source, but the producer region is the data read -----------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x00, 0x40)                # ld hl,$4000
    w(r, 0x153, 0x11, 0x00, 0xC0)                # ld de,$C000
    w(r, 0x156, 0x06, 0x06)                      # ld b,6
    w(r, 0x158, 0x00)
    w(r, 0x159, 0x2A, 0xEE, 0x5A, 0x12, 0x13, 0x05, 0x20, 0xF8)   # ld a,(hl+) ; xor $5A ; ld (de),a ; inc de ; dec b ; jr nz
    w(r, 0x161, 0xCD, 0x00, 0xC0)                # call $C000 (the decoded routine)
    w(r, 0x164, 0x76)                            # halt
    w(r, 0x4000, *[b ^ 0x5A for b in (0x3E, 0x42, 0xEA, 0x00, 0xD0, 0xC9)])
    save(out, "fix_wramgen", r)

    # --- lywait: a vblank wait loop on LY; LY is static for the explorer, only the
    # event probe (LY = 144 variant) gets out of it to the code at $0180 ----------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xF0, 0x44)                      # wait: ldh a,($44)
    w(r, 0x152, 0xFE, 0x90)                      # cp 144
    w(r, 0x154, 0x20, 0xFA)                      # jr nz,wait
    w(r, 0x156, 0xCD, 0x80, 0x01)                # call $0180 (after vblank)
    w(r, 0x159, 0x76)                            # halt
    w(r, 0x180, 0x3E, 0x77, 0xEA, 0x00, 0x80, 0xC9)   # ld a,$77 ; ld ($8000),a ; ret
    save(out, "fix_lywait", r)

    # --- jptable: ld hl,table ; ld a,[hl+] ; ld h,[hl] ; ld l,a ; jp hl.  Only the first
    # entry runs; the other two handlers are reached by the S4 operand table scan ---
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x70, 0x01, 0x2A, 0x66, 0x6F, 0xE9)
    w(r, 0x170, 0x80, 0x01, 0x90, 0x01, 0xA0, 0x01)
    for t in (0x180, 0x190, 0x1A0):
        w(r, t, 0x3C, 0x00, 0x18, 0xFE)          # inc a ; nop ; jr $
    save(out, "fix_jptable", r)

    # --- jptable3: the table has stride 3 ({lo, hi, bank}); the first entry runs, the others sit in banks 2 and 3 ---
    r = rom(4)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x70, 0x01, 0x2A, 0x66, 0x6F, 0xE9)
    w(r, 0x170, 0x80, 0x01, 0x00, 0x10, 0x40, 0x02, 0x20, 0x40, 0x03)
    w(r, 0x180, 0x3C, 0x00, 0x18, 0xFE)
    w(r, 2 * 0x4000 + 0x10, 0x3C, 0x00, 0x18, 0xFE)
    w(r, 3 * 0x4000 + 0x20, 0x3C, 0x00, 0x18, 0xFE)
    save(out, "fix_jptable3", r)

    # --- jptable_de: base in DE, index in HL (ld de,tbl ; ld hl,0 ; add hl,de ; ld a,(hl+) ; ld h,(hl) ; ld l,a ; jp hl) ---
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x11, 0x70, 0x01, 0x21, 0x00, 0x00, 0x19, 0x2A, 0x66, 0x6F, 0xE9)
    w(r, 0x170, 0x80, 0x01, 0x90, 0x01, 0xA0, 0x01)
    for t in (0x180, 0x190, 0x1A0):
        w(r, t, 0x3C, 0x00, 0x18, 0xFE)
    save(out, "fix_jptable_de", r)

    # --- provde: pointer read through DE (ld de,tbl ; ld a,(de) ; ld l,a ; inc de ; ld a,(de) ; ld h,a ; jp hl)
    # followed by an unreachable-by-execution branch: the jp hl target is proven statically (S3 BC/DE) ---
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x11, 0x70, 0x01, 0x1A, 0x6F, 0x13, 0x1A, 0x67, 0xE9)
    w(r, 0x170, 0x80, 0x01)
    w(r, 0x180, 0x3C, 0x00, 0x18, 0xFE)
    save(out, "fix_provde", r)

    # --- provbyte: the pointer devised byte by byte through BC — S3 byte-granular.
    # The fork: A comes from an IO read (unknown), so the z side's ld b,a leaves
    # B unknown and its jp hl stays unresolved (negative witness, "1 partial");
    # the nz side devises HL from ld b,$01/ld c,$90 and its jp hl is proven -> $0190 ---
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xF0, 0x44, 0xFE, 0x00, 0x28, 0x06, 0x06, 0x01, 0x0E, 0x90,
       0x18, 0x03, 0x78, 0x0E, 0x90, 0x60, 0x69, 0xE9)
    w(r, 0x190, 0x3C, 0x00, 0x18, 0xFE)
    save(out, "fix_provbyte", r)

    # --- hdma: CGB general-purpose HDMA, 256 bytes $4000 -> $8000 -------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x40, 0xE0, 0x51, 0xAF, 0xE0, 0x52, 0xAF, 0xE0, 0x53, 0xAF, 0xE0, 0x54,
       0x3E, 0x0F, 0xE0, 0x55, 0x76)
    for i in range(0x100):
        r[0x4000 + i] = (i * 7 + 3) & 0xFF
    save(out, "fix_hdma", r)

    # --- cgbbank: VBK=1 then SVBK=3 (only a CGB-mode core observes them) -------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x01, 0xE0, 0x4F, 0x3E, 0x03, 0xE0, 0x70, 0x76)
    save(out, "fix_cgbbank", r)

    # --- apu: a ROM byte stored to wave RAM, another to NR12 -------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xFA, 0x00, 0x40, 0xE0, 0x30, 0xFA, 0x01, 0x40, 0xE0, 0x12, 0x76)
    r[0x4000] = 0x5A
    r[0x4001] = 0xC4
    save(out, "fix_apu", r)

    # --- probes: serial start + MBC3 RTC register select -----------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x3E, 0x41, 0xE0, 0x01, 0x3E, 0x81, 0xE0, 0x02,
       0x3E, 0x08, 0xEA, 0x00, 0x40, 0xF0, 0x04, 0xF0, 0x41, 0xF0, 0x44, 0x76)
    save(out, "fix_probes", r)

    # --- pal: a ROM byte stored to BCPD ----------------------------------------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0xFA, 0x00, 0x40, 0xE0, 0x69, 0x76)
    r[0x4000] = 0x1F
    save(out, "fix_pal", r)

    # --- copyx: same loop but every byte is XOR-transformed -------------------
    # (a decompressor shape: the ranges match, the bytes do not)
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    w(r, 0x150, 0x21, 0x00, 0x40)                # ld hl,$4000
    w(r, 0x153, 0x11, 0x00, 0x80)                # ld de,$8000
    w(r, 0x156, 0x01, 0x00, 0x01)                # ld bc,$0100
    w(r, 0x159, 0x2A)                            # loop: ld a,(hl+)
    w(r, 0x15A, 0xEE, 0xFF)                      # xor $FF   (the transformation)
    w(r, 0x15C, 0x12)                            # ld (de),a
    w(r, 0x15D, 0x13)                            # inc de
    w(r, 0x15E, 0x0B)                            # dec bc
    w(r, 0x15F, 0x78)                            # ld a,b
    w(r, 0x160, 0xB1)                            # or c
    w(r, 0x161, 0x20, 0xF6)                      # jr nz,$0159
    w(r, 0x163, 0x76)                            # halt
    for i in range(0x100):
        r[0x4000 + i] = (i * 29 + 11) & 0xFF
    save(out, "fix_copyx", r)

    # --- nonsense: jump into echo RAM, jump into verbatim data, RET with a
    # stack pointer outside WRAM/HRAM — each is one nonsense eviction ---------
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    # echo RAM: jp $E000 (2 bytes of 0xFF there -> the slide guard would eat
    # it, so seed a real opcode: copy code to WRAM through the echo?  no —
    # the echo hit itself is the eviction, before anything runs)
    w(r, 0x150, 0x21, 0x00, 0xE0)                # ld hl,$E000
    w(r, 0x153, 0xE9)                            # jp (hl)
    w(r, 0x154, 0x76)                            # halt
    save(out, "fix_nsecho", r)

    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    # verbatim data: copy $0200..$02FF to VRAM (proven verbatim), then a
    # second forced path jumps into it
    w(r, 0x150, 0x21, 0x00, 0x02)                # ld hl,$0200
    w(r, 0x153, 0x11, 0x00, 0x80)                # ld de,$8000
    w(r, 0x156, 0x01, 0x00, 0x01)                # ld bc,$0100
    w(r, 0x159, 0x2A)                            # loop: ld a,(hl+)
    w(r, 0x15A, 0x12)                            # ld (de),a
    w(r, 0x15B, 0x13)                            # inc de
    w(r, 0x15C, 0x0B)                            # dec bc
    w(r, 0x15D, 0x78)                            # ld a,b
    w(r, 0x15E, 0xB1)                            # or c
    w(r, 0x15F, 0x20, 0xF8)                      # jr nz,$0159
    w(r, 0x161, 0x21, 0x00, 0x02)                # ld hl,$0200
    w(r, 0x164, 0xE9)                            # jp (hl)   -> into proven data
    for i in range(0x100):
        r[0x200 + i] = (i * 31 + 7) & 0xFF
    save(out, "fix_nsdata", r)

    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    # RET with the stack pointer in ROM: senseless return
    w(r, 0x150, 0x31, 0x00, 0x01)                # ld sp,$0100
    w(r, 0x153, 0xC9)                            # ret
    w(r, 0x154, 0x76)                            # halt
    save(out, "fix_nsstack", r)

def build_techniques_8bit(out):
    # SM83 (GB) technique fixtures 3/4/7 on work RAM $C1xx..$C3xx
    def gb(name, code, table=None):
        r = rom(2)
        w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
        r[0x150:0x150 + len(code)] = code
        if table:
            r[0x220:0x220 + len(table)] = table
        save(out, name, r)
    gb("fix_gb_save", bytes.fromhex("fa00c1 feaa 2004 3e01 1802 3e02 18fe"))
    gb("fix_gb_rng", bytes.fromhex("fa00c2 ee55 ea00c2 feaa 2802 18f2 3e01 18fe"))
    gb("fix_gb_index", bytes.fromhex("fa00c3 5f 1600 212002 19 7e fe03 2804 3e01 18fe 3e02 18fe"), bytes([0, 0, 0, 3] + [0] * 12))
    # HuC6280 (PCE) technique fixtures: MPR1 = work RAM ($2000..), code at $E000, table at $E020
    def pce(name, code, table=None):
        p = bytearray(0x4000)
        pro = bytes.fromhex("a9f8 5302")
        p[0:len(pro) + len(code)] = pro + code
        if table:
            p[0x20:0x20 + len(table)] = table
        p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
        with open(os.path.join(out, name + ".pce"), "wb") as f:
            f.write(p)
        print("wrote", name)
    pce("fix_pce_save", bytes.fromhex("ad0020 c9aa d004 a901 8002 a902 80fe"))
    pce("fix_pce_rng", bytes.fromhex("ad0020 4955 8d0020 c9aa f003 4c04e0 a901 80fe"))
    pce("fix_pce_ref", bytes([0xA9,0x40, 0x85,0x00, 0xA9,0xE0, 0x85,0x01, 0x80,0xFE]), bytes(0x20) + bytes([0xA9, 0x01, 0x60]))   # B9/B8: lda #$40 / sta $00 / lda #$E0 / sta $01 builds $E040
    pce("fix_pce_index", bytes.fromhex("ad0021 aa bd20e0 c903 f004 a901 8002 a902 80fe"), bytes([0, 0, 0, 3] + [0] * 12))
    # technique 8 (semantic cells): two conditional sites forking to the same target with the same RAM
    gb("fix_gb_index40", bytes.fromhex("fa00c3 5f 1600 212002 19 7e fe03 2804 3e01 18fe 3e02 18fe"), bytes([0] * 40 + [3] + [0] * 8))   # index 40 is outside the default 0..15
    gb("fix_gb_decomp", bytes.fromhex("212002 1100c0 0620 2a 12 13 12 13 05 20f8 18fe"), bytes(range(1, 33)))   # technique 6: 32 ROM bytes expanded 1:2
    gb("fix_gb_lyprobe", bytes.fromhex("f044 fe90 2804 3e01 18fe 3e02 18fe"))   # technique 2: one read of LY, branch on the first VBlank line
    gb("fix_gb_closure", bytes.fromhex("cd5701 0000 0000 18fe"))   # call $0157 ; return site (never reached) ; $0157: jr *
    gb("fix_gb_padstop", bytes.fromhex("cd5f01" + "00" * 12 + "18fe"))   # A13: the return site is a 12-byte padding run, an untrusted walk stops there
    gb("fix_gb_ptrstop", bytes.fromhex("cd0002" "004100420043" "76") + bytes(0x200 - 0x150 - 10 - 0) + bytes.fromhex("e1 232323232323 e9"))   # A13: the return site is an inline dispatch table (3 words), not code
    gb("fix_gb_cells", bytes.fromhex("af 2006 2004 00000000 18fe"))
    pce("fix_pce_decomp", bytes.fromhex("a200 a000 bd20e0 990020 c8 990020 c8 e8 e020 d0f0 80fe"), bytes(range(1, 33)))
    pce("fix_pce_status", bytes.fromhex("a9ff 5301 ad0000 2920 d004 a901 80fe a902 80fe"))   # technique 2: one VDC status read, branch on the VBlank flag
    # the pad probe: lda $1000 (MPR0 = $FF, the hardware page — at boot m0boy maps every MPR to
    # 0 but MPR7), bit 0 of the port is the I button (active low): the not-taken arm only runs
    # with the button held (kernel mask DP_IN_B1, alternative 0)
    pce("fix_pce_pad", bytes.fromhex("a9ff 5301 ad0010 2901 d002 80fe a901 80fe"))
    # vector seeds (G1): the HuC6280 vector table under the power-on MPR — two distinct handlers
    p = bytearray(0x4000)
    pro = bytes.fromhex("a9f8 5302")
    p[0:len(pro)] = pro
    p[4:6] = bytes.fromhex("80fe")             # bra self
    p[0x20:0x23] = bytes([0xE6, 0x00, 0x40])   # inc $00; rti
    p[0x30:0x33] = bytes([0xE6, 0x01, 0x40])   # inc $01; rti
    for v, tgt in ((0x1FF6, 0xE020), (0x1FF8, 0xE030), (0x1FFA, 0xE030), (0x1FFC, 0xE020)):
        p[v], p[v + 1] = tgt & 0xFF, tgt >> 8
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_vec.pce"), "wb") as f:
        f.write(p)
    pce("fix_pce_closure", bytes.fromhex("200be0 eaeaeaea 80fe"))
    # B8: page 1 (ROM $2000-$3FFF) never executes, so no window was journaled for it; its uncalled routine is still scanned
    # at the windows the mapper was seen to run code at
    pce("fix_pce_deadpage", bytes.fromhex("80fe"))
    with open(os.path.join(out, "fix_pce_deadpage.pce"), "r+b") as f:
        f.seek(0x2100); f.write(bytes.fromhex("a901 a200 e8 e003 d0fb 60"))
    # S2 TAM motif (kernel form): the executed path jumps over the block; the proof pass walks the
    # beq fall-through, the closure sees lda #1 / tam #$80 and walks the continuation under the
    # re-mapped MPR7 (page 1 holds nops + a self-loop at $E00E, 4 static-only bytes)
    p = bytearray(0x4000)
    p[0:4] = bytes.fromhex("a9f85302")
    p[4:14] = bytes.fromhex("a200 e000 f008 a901 5380")   # ldx/cpx/beq over lda #1 / tam #$80
    p[18:20] = bytes.fromhex("80fe")                       # $E012: the natural loop
    p[0x200E:0x2012] = bytes.fromhex("eaea80fe")           # page 1 at $E00E, the tam continuation
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_tam.pce"), "wb") as f:
        f.write(p)
    # same, mask $C0 (windows 6 and 7 both take page 1)
    p2 = bytearray(p)
    p2[7] = 0xC0
    with open(os.path.join(out, "fix_pce_tam2.pce"), "wb") as f:
        f.write(p2)
    # B8 on PCE, beyond the fixed bank: page 1 is mapped at $4000 (MPR2) and loops there; an uncalled routine sits in it at +$10
    q = bytearray(0x4000)
    q[0:11] = bytes.fromhex("a9f85302 a9015304 4c0040")
    q[0x2000:0x2002] = bytes.fromhex("80fe")
    q[0x2010:0x2018] = bytes.fromhex("a905a2078d002060")
    q[0x1FFE], q[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_page.pce"), "wb") as f:
        f.write(q)
    pce("fix_pce_cells", bytes.fromhex("a900 d006 d004 eaeaeaea 80fe"))
    # GBS rip verification fixture: the "engine" lives in bank 1, filled with a distinct byte
    # pattern so the zero-filled bank 0 can never be mistaken for it; fix_gbs.gbs carries
    # bank 1's bytes with a 16-byte patch, like a real rip whose sync code was replaced.
    r = rom(2)
    w(r, 0x100, 0x00, 0xC3, 0x50, 0x01)
    r[0x150:0x152] = b"\x18\xfe"                    # boot loop: the engine is only reachable by seed
    x = 1
    for i in range(0x4000):
        x ^= (x << 13) & 0xFFFFFFFF   # xorshift32 fill: no self-similar 16-byte window,
        x ^= x >> 17                  # so the fragment votes cannot be fooled
        x ^= (x << 5) & 0xFFFFFFFF
        r[0x4000 + i] = x & 0xFF
    w(r, 0x4100, 0x2A, 0xC9)                        # $4100 init: ld a,(hl+); ret
    w(r, 0x4200, 0x1A, 0xC9)                        # $4200 play: ld a,(de); ret
    w(r, 0x4380, 0x00, 0x01, 0x02, 0x03, 0x04)      # "MML" data the engine would read
    save(out, "fix_gbs", r)
    gbs = bytearray(112 + 0x4000)
    gbs[0:3] = b"GBS"
    gbs[3] = 1                                      # version
    gbs[4] = 2                                      # songs
    gbs[5] = 1                                      # first song
    gbs[6:8] = (0x4000).to_bytes(2, "little")       # load $4000: rip bank 0 = ROM bank 1
    gbs[8:10] = (0x4100).to_bytes(2, "little")      # init
    gbs[10:12] = (0x4200).to_bytes(2, "little")     # play
    gbs[12] = 0xFE                                  # sp $FFFE
    gbs[14:14 + len(b"FIXT ENGINE")] = b"FIXT ENGINE"
    gbs[112:112 + 0x4000] = r[0x4000:0x8000]
    gbs[112 + 0x3800:112 + 0x3810] = b"\xee" * 16   # a rip-style patch, 16 bytes of sync code replaced
    with open(os.path.join(out, "fix_gbs.gbs"), "wb") as f:
        f.write(gbs)
    print("wrote", os.path.join(out, "fix_gbs.gbs"), len(gbs))
