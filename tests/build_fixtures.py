#!/usr/bin/env python3
"""Builds the synthetic GB and Z80 fixtures for the deepeel test suite.

Every fixture is a minimal ROM exercising one exploration behaviour:
  branch     - both sides of a conditional + a ROM->VRAM copy loop
  mbc5       - bank switching through MBC5 registers, cross-bank calls
  dma        - OAM DMA from a ROM source ($FF46)
  irq        - IE/IF set by hand (IRQ forking) + a VBlank handler
  jumptable  - JP HL through a pointer table, both handlers reachable
  calldispatch - inline table behind a plain call to a dispatcher routine
  copytable  - code-pointer table copied ROM->WRAM then indexed there
  rstdispatch - rst $28 jump table inline after the call site
  jtproof    - JP HL through two entries of a table: the proof reaches the others
  dispatch   - indexed JP HL (ld hl,TABLE; add hl,de; ld h,(hl); jp hl): the table's other entries proven code
  loop       - infinite loop, must be contained by the guards
  unreach    - a data blob no code ever touches
  closure    - code left unvisited by a tiny budget, reached by direct flow
  bankdata   - data read through the banked window of an MBC5 cart
"""
import sys, os

def rom(banks=2, mbc=0x00, ram=0x00, cgb=0x00, title=b"FIXT"):
    r = bytearray(banks * 0x4000)
    r[0x134:0x134 + len(title)] = title[:16]
    r[0x143] = cgb
    r[0x147] = mbc
    r[0x148] = {2: 0, 4: 1, 8: 2, 16: 3, 32: 4, 64: 5}.get(banks, 0)
    r[0x149] = ram
    return r

def w(r, addr, *bs):
    r[addr:addr + len(bs)] = bytes(bs)

def save(out, name, r):
    path = os.path.join(out, name + ".gb")
    with open(path, "wb") as f:
        f.write(r)
    print("wrote", path, len(r))

def build(out):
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

def md_rom(size=0x1000):
    r = bytearray(size)
    r[0:4] = (0x00FFFE00).to_bytes(4, "big")      # initial SSP
    r[4:8] = (0x200).to_bytes(4, "big")           # reset vector
    for i in range(2, 64):                        # every other vector: reset code
        r[i * 4:i * 4 + 4] = (0x200).to_bytes(4, "big")
    r[0x100:0x110] = b"SEGA MEGA DRIVE "
    r[0x120:0x130] = b"DEEPEEL FIXTURE "
    r[0x1F0:0x1F3] = b"JUE"
    return r

def save_md(out, name, r):
    path = os.path.join(out, name + ".md")
    with open(path, "wb") as f:
        f.write(r)
    print("wrote", path, len(r))

def build_md(out):
    header = bytearray(64)
    header[:16] = b"Gens Movie TESTA"
    header[20:22] = b"33"
    with open(os.path.join(out, "fix_md_movie.gmv"), "wb") as f:
        f.write(header + bytes([0x7F, 0xFF, 0xFF, 0xF7, 0xFF, 0xFF]))
    import zipfile
    with zipfile.ZipFile(os.path.join(out, "fix_md_movie.bk2"), "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("Header.txt", "MovieVersion BizHawk v2.0\nPlatform GEN\nSHA1 00000000000000000000000000000000\n")
        z.writestr("Input Log.txt", "[Input]\nLogKey:#Power|Reset|#P1 Up|P1 Down|P1 Left|P1 Right|P1 A|P1 B|P1 C|P1 Start|P1 X|P1 Y|P1 Z|P1 Mode|\n"
                   + "|..|............|............|\n" * 3 + "|..|.......S....|............|\n" + "[/Input]\n")
    header[22] = 0x40
    with open(os.path.join(out, "fix_md_movie_state.gmv"), "wb") as f:
        f.write(header + bytes([0xFF, 0xFF, 0xFF]))
    # --- s4: moveq #0,d0 ; jmp 4(pc,d0.w) -> table of two bra.w handlers; only entry 0 runs ----
    r = md_rom()
    r[0x200:0x202] = bytes([0x70, 0x00])                 # moveq #0,d0
    r[0x202:0x206] = bytes([0x4E, 0xFB, 0x00, 0x04])     # jmp 4(pc,d0.w): base = $204 + 4 = $208
    r[0x208:0x20C] = bytes([0x60, 0x00, 0x00, 0x10])     # bra.w $21A
    r[0x20C:0x210] = bytes([0x60, 0x00, 0x00, 0x18])     # bra.w $226
    r[0x21A:0x21C] = bytes([0x4E, 0x71]); r[0x21C:0x21E] = bytes([0x60, 0xFE])
    r[0x226:0x228] = bytes([0x4E, 0x71]); r[0x228:0x22A] = bytes([0x4E, 0x71]); r[0x22A:0x22C] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4", r)
    # --- B9 on the 68000: an executed `lea $400.l,a0` designates a routine nothing calls ---
    r = md_rom()
    r[0x200:0x206] = bytes([0x41, 0xF9, 0x00, 0x00, 0x04, 0x00])   # lea $400.l,a0
    r[0x206:0x208] = bytes([0x60, 0xFE])                            # bra *
    r[0x400:0x402] = bytes([0x70, 0x07]); r[0x402:0x404] = bytes([0x4E, 0x75])   # moveq #7,d0 ; rts
    save_md(out, "fix_md_ref", r)
    # --- s4 with jsr: moveq #0,d0 ; jsr 4(pc,d0.w) -> same table; only entry 0 runs ----
    r = md_rom()
    r[0x200:0x202] = bytes([0x70, 0x00])
    r[0x202:0x206] = bytes([0x4E, 0xBB, 0x00, 0x04])     # jsr 4(pc,d0.w)
    r[0x208:0x20C] = bytes([0x60, 0x00, 0x00, 0x10])
    r[0x20C:0x210] = bytes([0x60, 0x00, 0x00, 0x18])
    r[0x21A:0x21C] = bytes([0x4E, 0x71]); r[0x21C:0x21E] = bytes([0x60, 0xFE])
    r[0x226:0x228] = bytes([0x4E, 0x71]); r[0x228:0x22A] = bytes([0x4E, 0x71]); r[0x22A:0x22C] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4j", r)
    # --- s4 with an address register: lea $210,a0 ; moveq #0,d0 ; jmp 0(a0,d0.w) -> table at $210 ----
    r = md_rom()
    r[0x200:0x206] = bytes([0x41, 0xF9, 0x00, 0x00, 0x02, 0x10])   # lea $00000210,a0
    r[0x206:0x208] = bytes([0x70, 0x00])                           # moveq #0,d0
    r[0x208:0x20C] = bytes([0x4E, 0xF0, 0x00, 0x00])               # jmp 0(a0,d0.w)
    r[0x210:0x214] = bytes([0x60, 0x00, 0x00, 0x08])               # bra.w $21A
    r[0x214:0x218] = bytes([0x60, 0x00, 0x00, 0x10])               # bra.w $226
    r[0x21A:0x21C] = bytes([0x4E, 0x71]); r[0x21C:0x21E] = bytes([0x60, 0xFE])
    r[0x226:0x228] = bytes([0x4E, 0x71]); r[0x228:0x22A] = bytes([0x4E, 0x71]); r[0x22A:0x22C] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4a", r)
    # --- word-offset table: moveq #0,d0 ; move.w $20C(pc,d0.w),d1 ; jmp $20C(pc,d1.w) ----
    r = md_rom()
    r[0x200:0x202] = bytes([0x70, 0x00])                           # moveq #0,d0
    r[0x202:0x206] = bytes([0x32, 0x3B, 0x00, 0x08])               # move.w 8(pc,d0.w),d1  (base $204+8 = $20C)
    r[0x206:0x20A] = bytes([0x4E, 0xFB, 0x10, 0x04])               # jmp 4(pc,d1.w)        (base $208+4 = $20C)
    r[0x20C:0x210] = bytes([0x00, 0x08, 0x00, 0x10])               # offsets: -> $214, -> $21C
    r[0x214:0x216] = bytes([0x4E, 0x71]); r[0x216:0x218] = bytes([0x60, 0xFE])
    r[0x21C:0x21E] = bytes([0x4E, 0x71]); r[0x21E:0x220] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4w", r)
    # --- pointer table behind a bare jmp (a1): movea.l 8(pc,d0.w),a1 ; jmp (a1) ----
    r = md_rom()
    r[0x200:0x202] = bytes([0x70, 0x00])                           # moveq #0,d0
    r[0x202:0x206] = bytes([0x22, 0x7B, 0x00, 0x08])               # movea.l 8(pc,d0.w),a1 (base $204+8 = $20C)
    r[0x206:0x208] = bytes([0x4E, 0xD1])                           # jmp (a1)
    r[0x20C:0x214] = bytes([0, 0, 0x02, 0x14, 0, 0, 0x02, 0x1C])   # longs: $214, $21C
    r[0x214:0x216] = bytes([0x4E, 0x71]); r[0x216:0x218] = bytes([0x60, 0xFE])
    r[0x21C:0x21E] = bytes([0x4E, 0x71]); r[0x21E:0x220] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4p", r)
    # --- same, base in a2 (not a0): lea $210,a2 ; moveq #0,d0 ; movea.l 0(a2,d0.w),a1 ; jmp (a1) ----
    r = md_rom()
    r[0x200:0x206] = bytes([0x45, 0xF9, 0x00, 0x00, 0x02, 0x10])   # lea $210,a2
    r[0x206:0x208] = bytes([0x70, 0x00])                           # moveq #0,d0
    r[0x208:0x20C] = bytes([0x22, 0x72, 0x00, 0x00])               # movea.l 0(a2,d0.w),a1
    r[0x20C:0x20E] = bytes([0x4E, 0xD1])                           # jmp (a1)
    r[0x210:0x218] = bytes([0, 0, 0x02, 0x20, 0, 0, 0x02, 0x28])   # longs: $220, $228
    r[0x220:0x222] = bytes([0x4E, 0x71]); r[0x222:0x224] = bytes([0x60, 0xFE])
    r[0x228:0x22A] = bytes([0x4E, 0x71]); r[0x22A:0x22C] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4p2", r)
    # --- pointer through a data register: move.l 0(a2,d0.w),d1 ; movea.l d1,a1 ; jmp (a1) ----
    r = md_rom()
    r[0x200:0x206] = bytes([0x45, 0xF9, 0x00, 0x00, 0x02, 0x10])   # lea $210,a2
    r[0x206:0x208] = bytes([0x70, 0x00])                           # moveq #0,d0
    r[0x208:0x20C] = bytes([0x22, 0x32, 0x00, 0x00])               # move.l 0(a2,d0.w),d1
    r[0x20C:0x20E] = bytes([0x22, 0x41])                           # movea.l d1,a1
    r[0x20E:0x210] = bytes([0x4E, 0xD1])                           # jmp (a1)
    r[0x210:0x218] = bytes([0, 0, 0x02, 0x20, 0, 0, 0x02, 0x28])   # longs: $220, $228
    r[0x220:0x222] = bytes([0x4E, 0x71]); r[0x222:0x224] = bytes([0x60, 0xFE])
    r[0x228:0x22A] = bytes([0x4E, 0x71]); r[0x22A:0x22C] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4p3", r)
    # --- one copy more: move.l 0(a2,d0.w),d1 ; move.l d1,d2 ; movea.l d2,a1 ; jmp (a1) ----
    r = md_rom()
    r[0x200:0x206] = bytes([0x45, 0xF9, 0x00, 0x00, 0x02, 0x10])   # lea $210,a2
    r[0x206:0x208] = bytes([0x70, 0x00])                           # moveq #0,d0
    r[0x208:0x20C] = bytes([0x22, 0x32, 0x00, 0x00])               # move.l 0(a2,d0.w),d1
    r[0x20C:0x20E] = bytes([0x24, 0x01])                           # move.l d1,d2
    r[0x20E:0x210] = bytes([0x22, 0x42])                           # movea.l d2,a1
    r[0x210:0x212] = bytes([0x4E, 0xD1])                           # jmp (a1)  (table moves to $214)
    r[0x214:0x21C] = bytes([0, 0, 0x02, 0x20, 0, 0, 0x02, 0x28])
    r[0x200:0x206] = bytes([0x45, 0xF9, 0x00, 0x00, 0x02, 0x14])   # lea $214,a2
    r[0x220:0x222] = bytes([0x4E, 0x71]); r[0x222:0x224] = bytes([0x60, 0xFE])
    r[0x228:0x22A] = bytes([0x4E, 0x71]); r[0x22A:0x22C] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4p4", r)
    # --- Am already at the entry: lea $210,a2 ; movea.l 0(a2),a1 ; jmp (a1) -> entries $220, $228 ----
    r = md_rom()
    r[0x200:0x206] = bytes([0x45, 0xF9, 0x00, 0x00, 0x02, 0x10])   # lea $210,a2
    r[0x206:0x20A] = bytes([0x22, 0x6A, 0x00, 0x00])               # movea.l 0(a2),a1
    r[0x20A:0x20C] = bytes([0x4E, 0xD1])                           # jmp (a1)
    r[0x210:0x218] = bytes([0, 0, 0x02, 0x20, 0, 0, 0x02, 0x28])
    r[0x220:0x222] = bytes([0x4E, 0x71]); r[0x222:0x224] = bytes([0x60, 0xFE])
    r[0x228:0x22A] = bytes([0x4E, 0x71]); r[0x22A:0x22C] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_s4p5", r)
    # --- longloop: a 5000-iteration boot loop before the idle loop (visit cap must not cut played sessions) ----
    r = md_rom()
    r[0x200:0x204] = bytes([0x30, 0x3C, 0x13, 0x88])     # move.w #5000,d0
    r[0x204:0x206] = bytes([0x51, 0xC8]); r[0x206:0x208] = bytes([0xFF, 0xFE])   # loop: dbf d0,loop
    r[0x208:0x20A] = bytes([0x60, 0xFE])                 # bra.s *
    save_md(out, "fix_md_longloop", r)
    # --- checksum: a Sonic-style sweep of $300..$3FFF (never "data read"), plus one real table read at $3000 ----
    r = md_rom(0x4000)
    r[0x200:0x206] = bytes([0x41, 0xF9, 0x00, 0x00, 0x03, 0x00])   # lea $300,a0
    r[0x206:0x20A] = bytes([0x34, 0x3C, 0x1D, 0x7F])               # move.w #$1D7F,d2
    r[0x20A:0x20C] = bytes([0xD2, 0x58])                           # loop: add.w (a0)+,d1
    r[0x20C:0x210] = bytes([0x51, 0xCA, 0xFF, 0xFC])               # dbf d2,loop
    r[0x210:0x216] = bytes([0x36, 0x39, 0x00, 0x00, 0x30, 0x00])   # move.w $3000,d3 (a real data read, after the sweep)
    r[0x216:0x218] = bytes([0x60, 0xFE])                           # bra.s *
    for i in range(0x300, 0x4000):
        if not 0x200 <= i < 0x218 and not 0x3000 <= i < 0x3002:
            r[i] = (i * 73 + 41) & 0xFF | 1    # non-zero, never padding
    save_md(out, "fix_md_checksum", r)
    # --- dma: VDP regs, then a ROM->VRAM DMA of 16 words from $000400 ---------
    r = md_rom()
    pc = 0x200
    for v in (0x8114, 0x9310, 0x9400, 0x9500, 0x9602):   # DMA on, len=$10, src=$400>>1
        r[pc:pc + 8] = bytes([0x33, 0xFC, v >> 8, v & 0xFF, 0x00, 0xC0, 0x00, 0x04])
        pc += 8
    r[pc:pc + 10] = bytes([0x23, 0xFC, 0x40, 0x00, 0x00, 0x80, 0x00, 0xC0, 0x00, 0x04])
    pc += 10
    r[pc:pc + 2] = bytes([0x60, 0xFE])                   # bra.s * : bounded by the budget
    for i in range(0x20):
        r[0x400 + i] = i
    save_md(out, "fix_md_dma", r)
    # Start 16 bytes before the end of ROM, so the DMA faults halfway through.
    r[0x21A:0x21C] = bytes([0x95, 0xF8])
    r[0x222:0x224] = bytes([0x96, 0x07])
    save_md(out, "fix_md_dma_fault", r)
    # Four words copied by MOVE.W directly from ROM to the VDP data port.
    r = md_rom()
    code = bytes.fromhex("33fc 8f02 00c0 0004 23fc 4000 0000 00c0 0004 "
                         "41f9 0000 0400 7003 33d8 00c0 0000 51c8 fff8 60fe")
    r[0x200:0x200 + len(code)] = code
    r[0x400:0x408] = bytes.fromhex("1234 5678 9abc def0")
    save_md(out, "fix_md_cpu_vram", r)
    r = md_rom()
    code = bytes.fromhex("33fc 8f02 00c0 0004 23fc 4000 0000 00c0 0004 "
                         "41f9 0000 0400 43f9 00c0 0000 7203 3018 3280 51c9 fffa 60fe")
    r[0x200:0x200 + len(code)] = code
    r[0x400:0x408] = bytes.fromhex("1234 5678 9abc def0")
    save_md(out, "fix_md_cpu_vram_reg", r)
    code = bytes.fromhex("33fc 8f02 00c0 0004 23fc 4000 0000 00c0 0004 "
                         "41f9 0000 0400 43f9 00c0 0000 7203 3018 4e71 3280 51c9 fff8 60fe")
    r[0x200:0x200 + len(code)] = code
    save_md(out, "fix_md_cpu_vram_gap", r)
    # A3: two dbra loops at $204 and $10204 (same low 16 bits), 40 iterations each
    r = md_rom(0x20000)
    code = bytes.fromhex("303c 0027 51c8 fffe 4ef9 0001 0200")
    r[0x200:0x200 + len(code)] = code
    code = bytes.fromhex("303c 0027 51c8 fffe 60fe")
    r[0x10200:0x10200 + len(code)] = code
    save_md(out, "fix_md_alias", r)
    # A1/A2: CPU copy ROM -> work RAM of NON-ZERO bytes, byte-wise (move.b) and long-wise (move.l)
    for name, op, cnt in (("fix_md_copy_b", "12d8", "720f"), ("fix_md_copy_l", "22d8", "7203")):
        r = md_rom()
        code = bytes.fromhex("41f9 0000 0400 43f9 00ff 0000 " + cnt + " " + op + " 51c9 fffc 60fe")
        r[0x200:0x200 + len(code)] = code
        for i in range(16): r[0x400 + i] = 0x31 + 7 * i
        save_md(out, name, r)
    # A 4-byte routine ($0400) copied word by word to work RAM, then called there (rtcode ROM source).
    r = md_rom()
    code = bytes.fromhex("41f9 0000 0400 43f9 00ff 0000 7201 32d8 51c9 fffc 4eb9 00ff 0000 60fe")
    r[0x200:0x200 + len(code)] = code
    r[0x400:0x404] = bytes.fromhex("7042 4e75")
    save_md(out, "fix_md_ramsrc", r)
    # Generated code: a ROM word is read, inverted, and stored to RAM, then an immediate rts is stored; called there.
    r = md_rom()
    code = bytes.fromhex("41f9 0000 0400 3010 4640 33c0 00ff 0000 33fc 4e75 00ff 0002 4eb9 00ff 0000 60fe")
    r[0x200:0x200 + len(code)] = code
    r[0x400:0x402] = bytes.fromhex("8fbd")
    save_md(out, "fix_md_ramgen", r)
    # taint through exg and movem: word read from ROM, swapped between registers, stored by movem, executed
    r = md_rom()
    code = bytes.fromhex("41f9 0000 0400 43f9 00ff 0000 3210 c342 4891 0004 4eb9 00ff 0000 60fe")
    r[0x200:0x200 + len(code)] = code
    r[0x400:0x402] = bytes.fromhex("4e75")
    save_md(out, "fix_md_ramexg", r)
    # A 2 MiB+ cartridge with SRAM overlay: execute and read SRAM without
    # accidentally attributing those accesses to the covered ROM bytes.
    r = md_rom()
    r.extend(bytes(0x200004 - len(r)))
    code = bytes.fromhex("13fc 0001 00a1 30f1 33fc 60fe 0020 0000 "
                         "1039 0020 0002 4ef9 0020 0000")
    r[0x200:0x200 + len(code)] = code
    r[0x200000:0x200004] = bytes.fromhex("4e71 1234")
    save_md(out, "fix_md_sram_overlay", r)

    # --- smc: code written to work RAM, executed, then rewritten ------------------
    r = md_rom()
    code = bytes.fromhex("33fc 4e71 00ff 0000 33fc 4e75 00ff 0002 4eb9 00ff 0000 "
                         "33fc 4e71 00ff 0000 60fe")
    r[0x200:0x200 + len(code)] = code
    save_md(out, "fix_md_smc", r)

    # --- fork: tst.w d0 / bne.s (not taken naturally) / both sides end in bra.s * -
    r = md_rom()
    r[0x200:0x20C] = bytes([0x4A, 0x40, 0x66, 0x04, 0x4E, 0x71, 0x60, 0xFE, 0x4E, 0x71, 0x60, 0xFE])
    save_md(out, "fix_md_fork", r)
    # Two natural ROM reads from one instruction in a counted loop.
    r = md_rom()
    r[0x200:0x20E] = bytes([0x70, 0x01, 0x32, 0x39, 0, 0, 0x04, 0x00,
                            0x51, 0xC8, 0xFF, 0xF8, 0x60, 0xFE])
    save_md(out, "fix_md_reader", r)
    r[0x20C:0x214] = bytes.fromhex("3239 0000 0400 60fe")
    save_md(out, "fix_md_reader_overlap", r)
    # The second branch's alternative returns to an already executed PC with
    # a different D0. Address-only eviction must not discard the snapshot.
    r = md_rom()
    r[0x200:0x20E] = bytes([0x70, 0x00, 0x4A, 0x00, 0x66, 0x0A,
                            0x70, 0x01, 0x4A, 0x00, 0x67, 0xF6, 0x60, 0xFE])
    r[0x210:0x212] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_revisit", r)
    # Poll controller 1 repeatedly; probes apply to the next poll.
    r = md_rom()
    r[0x200:0x208] = bytes([0x10, 0x39, 0x00, 0xA1, 0x00, 0x03, 0x60, 0xF8])
    save_md(out, "fix_md_pad", r)
    # Continue only when Right is read as pressed (active low).
    r = md_rom()
    r[0x200:0x210] = bytes([0x10, 0x39, 0x00, 0xA1, 0x00, 0x03,
                            0x08, 0x00, 0x00, 0x03, 0x66, 0xF4,
                            0x4E, 0x71, 0x60, 0xFE])
    save_md(out, "fix_md_pad_effect", r)
    # Six-button detection: pulse TH three times, then read with TH low; bits 0-3 read
    # as zero only on a six-button pad.  The probes apply to the next poll, hence the loop.
    r = md_rom()
    code = bytearray()
    for v in (0, 0x40, 0, 0x40, 0, 0x40, 0):
        code += bytes([0x13, 0xFC, 0x00, v, 0x00, 0xA1, 0x00, 0x03])
    # moveq #0,d0 ; move.b $A10003,d0 ; andi.w #15,d0 ; move.b 8(pc,d0.w),d1 ; bra loop
    # no branch depends on the pad (a branch forks both sides): the data byte read tells
    code += bytes([0x70, 0x00, 0x10, 0x39, 0x00, 0xA1, 0x00, 0x03, 0x02, 0x40, 0x00, 0x0F,
                   0x12, 0x3B, 0x00, 0x08, 0x60, 0xB6, 0x4E, 0x71, 0x4E, 0x71])
    r[0x200:0x200 + len(code)] = code
    r[0x24E] = 0xAA; r[0x251] = 0xBB
    save_md(out, "fix_md_pad6", r)
    r = md_rom()
    r[0x200:0x206] = bytes([0x10, 0x39, 0x00, 0xA2, 0x00, 0x00])
    save_md(out, "fix_md_fault", r)
    r = md_rom()
    r[0x200:0x20C] = bytes([0x26, 0x7C, 0x00, 0x00, 0x12, 0x34,
                            0x10, 0x39, 0x00, 0xA2, 0x00, 0x00])
    save_md(out, "fix_md_fault_reg", r)
    r = md_rom()
    r[0x200:0x20E] = bytes([0x33, 0xFC, 0x12, 0x34, 0x00, 0xFF, 0x10, 0x00,
                            0x10, 0x39, 0x00, 0xA2, 0x00, 0x00])
    save_md(out, "fix_md_watch", r)
    r = md_rom()
    r[0x200:0x20E] = bytes([0x4A, 0x40, 0x66, 0x04, 0x4E, 0x71, 0x60, 0xFE,
                            0x10, 0x39, 0x00, 0xA2, 0x00, 0x00])
    save_md(out, "fix_md_fork_fault", r)
    # --- dbcc: moveq #0,d0 / dbf d0,* / nop / bra.s * ---------------------------
    r = md_rom()
    r[0x200:0x20A] = bytes([0x70, 0x00, 0x51, 0xC8, 0xFF, 0xFE, 0x4E, 0x71, 0x60, 0xFE])
    save_md(out, "fix_md_dbcc", r)
    # --- loop: a single bra.s * (loop bound must report saturation) ------------
    r = md_rom()
    r[0x200:0x202] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_loop", r)
    # --- indirect: movea.l #$300,a0 / jmp (a0) -> bra.s * at $300 -------------
    r = md_rom()
    r[0x200:0x208] = bytes([0x20, 0x7C, 0x00, 0x00, 0x03, 0x00, 0x4E, 0xD0])
    r[0x300:0x302] = bytes([0x60, 0xFE])
    save_md(out, "fix_md_ind", r)
    # --- padding: nop then a long run of zero words (ori.b #0,d0 slide) --------
    r = md_rom()
    r[0x200:0x202] = bytes([0x4E, 0x71])
    save_md(out, "fix_md_zeros", r)
    # --- dispatch: never-read table {$300,$310,$320} of code pointers at $400 ---
    r = md_rom()
    r[0x200:0x202] = bytes([0x60, 0xFE])
    for t in (0x300, 0x310, 0x320):
        r[t:t + 6] = bytes([0x70, 0x01, 0x4E, 0x71, 0x60, 0xFE])
    r[0x400:0x40C] = bytes([0, 0, 3, 0, 0, 0, 3, 0x10, 0, 0, 3, 0x20])
    save_md(out, "fix_md_disp", r)
    # --- static: beq.s taken (fall-through never forked with --fork-cap 0) + an unread
    # pointer table at $400 whose targets are not code ---
    r = md_rom()
    r[0x200:0x20A] = bytes([0x70, 0x00, 0x67, 0x04, 0x70, 0x01, 0x4E, 0x71, 0x60, 0xFE])
    for i, t in enumerate((0x500, 0x504, 0x508, 0x50C, 0x510)):
        r[0x400 + i * 4:0x404 + i * 4] = t.to_bytes(4, "big")
    r[0x3F8:0x400] = bytes([0x11]) * 8
    r[0x500:0x520] = bytes([0xAA]) * 0x20
    save_md(out, "fix_md_static", r)
    # --- static BSR: beq.s taken; the unexecuted bsr.s at $204 calls $210, which an executed bsr.s ($230) showed returns,
    # so its fall-through ($206 moveq/nop/bra) is swept as code ---
    r = md_rom()
    r[0x200:0x204] = bytes([0x70, 0x00, 0x67, 0x2C])
    r[0x204:0x20C] = bytes([0x61, 0x0A, 0x70, 0x01, 0x4E, 0x71, 0x60, 0xFE])
    r[0x210:0x212] = bytes([0x4E, 0x75])
    r[0x230:0x234] = bytes([0x61, 0xDE, 0x60, 0xFE])
    save_md(out, "fix_md_staticbsr", r)
    # --- siblings: DMA of $400 (16 words) + a longword table {$400,$600,$800} read at $300
    r = md_rom()
    pc = 0x200
    for v in (0x8114, 0x9310, 0x9400, 0x9500, 0x9602):
        r[pc:pc + 8] = bytes([0x33, 0xFC, v >> 8, v & 0xFF, 0x00, 0xC0, 0x00, 0x04])
        pc += 8
    r[pc:pc + 10] = bytes([0x23, 0xFC, 0x40, 0x00, 0x00, 0x80, 0x00, 0xC0, 0x00, 0x04])
    pc += 10
    r[pc:pc + 6] = bytes([0x20, 0x39, 0x00, 0x00, 0x03, 0x00])   # move.l ($300).l,d0
    pc += 6
    r[pc:pc + 2] = bytes([0x60, 0xFE])
    r[0x300:0x30C] = bytes([0, 0, 4, 0, 0, 0, 6, 0, 0, 0, 8, 0])
    for i in range(0x20):
        r[0x400 + i] = i
    save_md(out, "fix_md_sib", r)
    # --- vint: enable V-int (reg1 bit 5), vector 30 -> $300, main loop bra.s * --
    r = md_rom()
    r[30 * 4:30 * 4 + 4] = (0x300).to_bytes(4, "big")
    r[0x200:0x208] = bytes([0x33, 0xFC, 0x81, 0x64, 0x00, 0xC0, 0x00, 0x04])
    r[0x208:0x20C] = bytes([0x46, 0xFC, 0x20, 0x00])        # move #$2000,sr (unmask)
    r[0x20C:0x20E] = bytes([0x60, 0xFE])
    r[0x300:0x302] = bytes([0x4E, 0x73])                 # rte
    save_md(out, "fix_md_vint", r)
    r[0x208:0x20C] = bytes([0x60, 0xFE, 0x4E, 0x71])     # keep reset SR interrupt mask
    save_md(out, "fix_md_vint_masked", r)
    # --- hint: enable H-int (reg0 bit 4), vector 28 -> $300, main loop bra.s * --
    # (same shape as vint but on the scanline interrupt: the explorer must
    # fork level 4 too, not only V-int)
    r = md_rom()
    r[28 * 4:28 * 4 + 4] = (0x300).to_bytes(4, "big")
    r[0x200:0x208] = bytes([0x33, 0xFC, 0x80, 0x10, 0x00, 0xC0, 0x00, 0x04])
    r[0x208:0x20C] = bytes([0x46, 0xFC, 0x20, 0x00])        # move #$2000,sr (mask < 4)
    r[0x20C:0x20E] = bytes([0x60, 0xFE])
    r[0x300:0x302] = bytes([0x4E, 0x73])                 # rte
    save_md(out, "fix_md_hint", r)
    r[0x208:0x20C] = bytes([0x60, 0xFE, 0x4E, 0x71])     # keep reset SR interrupt mask
    save_md(out, "fix_md_hint_masked", r)

def build_md_techniques(out):
    # 68000 technique fixtures (3 save signature, 4 volatile byte, 7 index replay) on work RAM $FFC100..
    def prog(name, code, table=None):
        r = md_rom()
        r[0x200:0x200 + len(code)] = code
        if table:
            r[0x230:0x230 + len(table)] = table
        save_md(out, name, r)
    prog("fix_md_save", bytes.fromhex("1039 00ffc100 0c00 00aa 6604 7001 6002 7002 60fe"))
    prog("fix_md_decomp", bytes.fromhex("41f9 00000230 43f9 00ffc000 701f 12d8 12c1 51c8 fffa 60fe"), bytes(range(1, 33)))
    prog("fix_md_status", bytes.fromhex("3039 00c00004 0240 0008 6604 7201 60fe 7202 60fe"))   # technique 2: one VDP status read, branch on the VBlank flag
    prog("fix_md_closure", bytes.fromhex("4eb9 0000020a 4e71 4e71 60fe"))
    # C3 concrete-stack returns, 68000: the machine's A7 minus the jsr push holds the return
    # address, read big-endian 4 bytes; the seeded walk from the bne inside the callee proves it
    prog("fix_md_stackret", bytes.fromhex(
        "4eb9 00000210"          # $200: jsr $210.l
        " 60fe"                  # $206: bra * (hangs)
        " 4e714e714e714e71"      # $208: nops to $210
        " 3039 00ff 0000"        # $210: move.w ($FF0000),d0
        " 6604"                  # $216: bne.s $21c
        " 4e75"                  # $218: rts
        " 4e71"                  # $21a: nop
        " 4e75"))                # $21c: rts
    prog("fix_md_cells", bytes.fromhex("7000 6606 6604 4e714e71 60fe"))   # technique 8: two Bne sites, same target, same RAM
    prog("fix_md_rng", bytes.fromhex("1039 00ffc200 0a00 0055 13c0 00ffc200 0c00 00aa 6702 60e8 7001 60fe"))
    prog("fix_md_index", bytes.fromhex("1039 00ffc300 0280 0000 000f 41f9 00000230 1230 0000 0c01 0003 6704 7001 60fe 7002 60fe"),
         bytes([0, 0, 0, 3] + [0] * 12))

def build_md_z80(out):
    # 68000 stops the Z80 bus, copies a 13-byte Z80 program from ROM $400 into
    # Z80 RAM, releases the bus. The Z80 reads ROM $320 through the bank window
    # and writes it to the YM2612 DAC (register $2A).
    r = md_rom()
    code = bytes.fromhex("33fc 0100 00a1 1100 33fc 0100 00a1 1200 "
                         "41f9 0000 0400 43f9 00a0 0000 700c 12d8 51c8 fffc "
                         "33fc 0000 00a1 1100" + " 4e71" * 64 + " 1039 00a0 0000 60fe")
    r[0x200:0x200 + len(code)] = code
    r[0x400:0x40D] = bytes.fromhex("3e2a 32 0040 3a 2083 32 0140 18fe")
    r[0x320] = 0xAB
    save_md(out, "fix_md_z80", r)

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


def build_nes_pce(out):
    # NES NROM-256 (2 x 16 KiB PRG + 8 KiB CHR): LDA $9000 / BNE (both sides) /
    # STA $4014 (OAM DMA from page $80); vectors -> $8000
    rom = bytearray(16 + 2 * 0x4000 + 0x2000)
    rom[0:4] = b"NES\x1a"
    rom[4], rom[5] = 2, 1
    code = bytes([0xAD, 0x00, 0x90, 0xD0, 0x05, 0xA9, 0x11, 0x4C, 0x0C, 0x80, 0xA9, 0x22, 0x85, 0x10,
                  0xA9, 0x80, 0x8D, 0x14, 0x40, 0x4C, 0x13, 0x80])
    rom[16:16 + len(code)] = code
    rom[16 + 0x1000] = 0x01
    for v in (0xFFFA, 0xFFFC, 0xFFFE):  # vectors live at the end of the last 16 KiB PRG bank
        o = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        rom[o:o + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_branch.nes"), "wb") as f:
        f.write(rom)
    # 6502 technique fixtures (3 save signature, 4 volatile byte, 7 index replay): RAM load at $8000
    def nes_prog(name, code, table=None, nmi=None, handler=None):
        n = bytearray(16 + 2 * 0x4000 + 0x2000)
        n[0:4] = b"NES\x1a"
        n[4], n[5] = 2, 1
        n[16:16 + len(code)] = code
        if table:
            n[16 + 0x20:16 + 0x20 + len(table)] = table
        for v in (0xFFFA, 0xFFFC, 0xFFFE):
            q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
            n[q:q + 2] = bytes([0x00, 0x80])
        if nmi is not None:
            n[16 + nmi:16 + nmi + len(handler)] = handler
            q = 16 + 0x4000 + 0x3FFA
            n[q:q + 2] = bytes([nmi & 0xFF, 0x80 | (nmi >> 8)])
        with open(os.path.join(out, name), "wb") as f:
            f.write(n)
    # NMI enabled, spin; the handler counts frames (IRQ forks and timing jitter, techniques 2/9)
    nes_prog("fix_nes_nmi.nes", bytes([0xA9,0x80, 0x8D,0x00,0x20, 0x4C,0x05,0x80]), nmi=0x10, handler=bytes([0xE6,0x10, 0x40]))
    # C3 concrete-stack returns, 6502: the seeded walk from the bne inside the callee carries the
    # machine's own S, so only the stack proves the continuation at $8003 across the two rts
    nes_prog("fix_nes_stackret.nes", bytes([0x20,0x10,0x80,            # jsr $8010
                                            0x4C,0x03,0x80,            # $8003: jmp $8003 (hangs)
                                            0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,
                                            0xAD,0x00,0x20,            # $8010: lda $2000 (PPU status)
                                            0xC9,0x80,                 # cmp #$80
                                            0xD0,0x02,                 # bne $8019
                                            0x60,                      # $8017: rts
                                            0x60]))                    # $8019: rts
    nes_prog("fix_nes_save.nes", bytes([0xAD,0x00,0x03, 0xC9,0xAA, 0xD0,0x05, 0xA9,0x01, 0x4C,0x0E,0x80, 0xA9,0x02, 0x4C,0x0E,0x80]))
    nes_prog("fix_nes_decomp.nes", bytes([0xA2,0x00, 0xA0,0x00, 0xBD,0x20,0x80, 0x99,0x00,0x03, 0xC8, 0x99,0x00,0x03, 0xC8, 0xE8, 0xE0,0x20, 0xD0,0xF0, 0x4C,0x14,0x80]), bytes(range(1, 33)))
    # C12: strobe, then read $4017 (pad 2) once into $00 and spin
    # B8 on NES: a routine nothing calls at $8100 (speculative), the loop at $8000 never reaches it
    g = bytearray(0x108); g[0:3] = bytes([0x4C, 0x00, 0x80]); g[0x100:0x108] = bytes([0xA9, 0x01, 0x8D, 0x00, 0x03, 0xA9, 0x02, 0x60])
    nes_prog("fix_nes_gap.nes", bytes(g))
    # B10: the cartridge RAM at $6000 holds the 0x55 pattern or not
    # B11: the DMC sample DMA ($4015 bit 4 with $4012=0, $4013=1: 17 bytes at $C000) is a hardware copy of ROM bytes
    nes_prog("fix_nes_dmc.nes", bytes.fromhex("a900 8d1240 a901 8d1340 a910 8d1540 4c0f80"))
    nes_prog("fix_nes_sram.nes", bytes([0xAD,0x00,0x60, 0xC9,0x55, 0xD0,0x05, 0xA9,0x01, 0x4C,0x0E,0x80, 0xA9,0x02, 0x4C,0x0E,0x80]))
    nes_prog("fix_nes_pad2.nes", bytes([0xA9,0x01, 0x8D,0x16,0x40, 0xA9,0x00, 0x8D,0x16,0x40, 0xAD,0x17,0x40, 0x85,0x00, 0x4C,0x0F,0x80]))
    # B1: one pad-read site revisited under four values of the mode byte $00 (the semantic cell changes each time)
    nes_prog("fix_nes_probectx.nes", bytes([0xA9,0x00, 0x85,0x00, 0xAD,0x16,0x40, 0xA5,0x00, 0xE6,0x00, 0xC9,0x04, 0xD0,0xF5, 0x4C,0x0F,0x80]))
    nes_prog("fix_nes_closure.nes", bytes([0x20,0x07,0x80, 0xEA,0xEA,0xEA,0xEA, 0x4C,0x07,0x80]))
    nes_prog("fix_nes_cells.nes", bytes([0xA9,0x00, 0xD0,0x06, 0xD0,0x04, 0xEA,0xEA,0xEA,0xEA, 0x4C,0x0A,0x80]))   # technique 8: two BNE sites, same target
    nes_prog("fix_nes_rng.nes", bytes([0xAD,0x00,0x03, 0x49,0x55, 0x8D,0x00,0x03, 0xC9,0xAA, 0xF0,0x03, 0x4C,0x00,0x80, 0xA9,0x01, 0x4C,0x11,0x80]))
    # MMC3 scanline IRQ (mapper 4): enable the counter through $C000/$C001/$E001,
    # spin on $2002; after two visible lines the IRQ fires, the handler at $8020
    # counts in $10 and returns — the bridge raises cpu.irq_line per its scanline
    # approximation, the machine services it and the kernel forks it (irq_alt)
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    n[6] = 0x40            # mapper 4 low nibble
    n[7] = 0x00            # mapper 4 high nibble
    mmc3_code = bytes([
        0x58,                          # $8000: cli (the 6502 boots with I set)
        0xA9, 0x02, 0x8D, 0x00, 0xC0,  # $8001: lda #2; sta $C000 (latch = 2 lines)
        0x8D, 0x01, 0xC0,              # $8006: sta $C001 (reload now)
        0xA9, 0x01, 0x8D, 0x01, 0xE0,  # $8009: lda #1; sta $E001 (enable)
        0xAD, 0x02, 0x20,              # $800E: lda $2002 (spin)
        0x4C, 0x0E, 0x80,              # $8011: jmp $800E
        0xEA, 0xEA, 0xEA, 0xEA,        # $8014-$8017: padding
        0xEA, 0xEA, 0xEA, 0xEA,        # $8018-$801B
        0xEA, 0xEA, 0xEA, 0xEA,        # $801C-$801F
        0xE6, 0x10, 0x40,              # $8020: inc $10; rti (the handler)
    ])
    n[16:16 + len(mmc3_code)] = mmc3_code
    for v, t in ((0xFFFA, 0x8000), (0xFFFC, 0x8000), (0xFFFE, 0x8020)):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([t & 0xFF, t >> 8])
    with open(os.path.join(out, "fix_nes_mmc3.nes"), "wb") as f:
        f.write(n)
    # NES jmp (abs) word table: the natural flow takes entry 0 ($8040), entry 1
    # ($8050) is only reachable through the static table walk (audit E5)
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    n[16:16 + 3] = bytes([0x6C, 0x20, 0x80])          # $8000: jmp ($8020) — the table at $8020
    n[16 + 0x20:16 + 0x24] = bytes([0x40, 0x80, 0x50, 0x80])   # $8020: words $8040, $8050
    n[16 + 0x40:16 + 0x48] = bytes([0xA9, 0x01, 0x4C, 0x60, 0x80, 0xEA, 0xEA, 0xEA])  # $8040: lda #1; jmp $8060
    n[16 + 0x50:16 + 0x58] = bytes([0xA9, 0x02, 0x4C, 0x60, 0x80, 0xEA, 0xEA, 0xEA])  # $8050: lda #2; jmp $8060
    n[16 + 0x60:16 + 0x63] = bytes([0x4C, 0x60, 0x80])   # $8060: jmp $8060 (self)
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_jmpind.nes"), "wb") as f:
        f.write(n)
    # same, but the word table sits at an ODD address ($8021): a 6502 table has no alignment rule (A10)
    n[16 + 0x20:16 + 0x24] = bytes(4)
    n[16:16 + 3] = bytes([0x6C, 0x21, 0x80])
    n[16 + 0x21:16 + 0x25] = bytes([0x40, 0x80, 0x50, 0x80])
    with open(os.path.join(out, "fix_nes_jmpind_odd.nes"), "wb") as f:
        f.write(n)
    nes_prog("fix_nes_index.nes", bytes([0xAD,0x00,0x04, 0xAA, 0xBD,0x20,0x80, 0xC9,0x03, 0xF0,0x05, 0xA9,0x01, 0x4C,0x0D,0x80, 0xA9,0x02, 0x4C,0x12,0x80]),
             bytes([0,0,0,3] + [0] * 12))
    # B4 on 6502: a word table of 12 code pointers; the byte at index 20 (the low byte of word 10) is 3, past the default bound 15
    tw = bytearray()
    for i in range(12): tw += bytes([0x03, 0x80]) if i == 10 else bytes([0x40, 0x80])
    nes_prog("fix_nes_index20.nes", bytes([0xAD,0x00,0x04, 0xAA, 0xBD,0x20,0x80, 0xC9,0x03, 0xF0,0x05, 0xA9,0x01, 0x4C,0x0D,0x80, 0xA9,0x02, 0x4C,0x12,0x80]), bytes(tw))
    # B9 on 6502: `lda #$40 / sta $00 / lda #$80 / sta $01` builds the address $8040 of a routine nothing calls
    nes_prog("fix_nes_ref.nes", bytes([0xA9,0x40, 0x85,0x00, 0xA9,0x80, 0x85,0x01, 0x4C,0x08,0x80]), bytes(0x20) + bytes([0xA9, 0x01, 0x60]))
    # NES PPU status poll: LDA $2002 / BMI done / JMP poll; done stores and idles (technique 2)
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0xAD, 0x02, 0x20, 0x30, 0x03, 0x4C, 0x00, 0x80, 0xA9, 0x55, 0x85, 0x10, 0x4C, 0x0C, 0x80])
    n[16:16 + len(code)] = code
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        o = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[o:o + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_ppupoll.nes"), "wb") as f:
        f.write(n)
    # NES pad reader: strobe $4016, read A, branch, loop (pad probes fork per button)
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0xA9, 0x01, 0x8D, 0x16, 0x40, 0xA9, 0x00, 0x8D, 0x16, 0x40,
                  0xAD, 0x16, 0x40, 0x29, 0x01, 0xD0, 0x03, 0xEA, 0xEA, 0x4C, 0x00, 0x80])
    n[16:16 + len(code)] = code
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_pad.nes"), "wb") as f:
        f.write(n)
    # NES indirect jump: pointer in RAM -> $8010, jmp ($0200); target spins
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0xA9, 0x10, 0x8D, 0x00, 0x02, 0xA9, 0x80, 0x8D, 0x01, 0x02, 0x6C, 0x00, 0x02])
    n[16:16 + len(code)] = code
    n[16 + 0x10:16 + 0x10 + 3] = bytes([0x4C, 0x10, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_ind.nes"), "wb") as f:
        f.write(n)
    # NES CPU-loop copy: $2006 <- $2000, then 16x (lda $8100,x / sta $2007 / inx)
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0xA9, 0x20, 0x8D, 0x06, 0x20, 0xA9, 0x00, 0x8D, 0x06, 0x20, 0xA2, 0x00,
                  0xBD, 0x00, 0x81, 0x8D, 0x07, 0x20, 0xE8, 0xE0, 0x10, 0xD0, 0xF5, 0x4C, 0x17, 0x80])
    n[16:16 + len(code)] = code
    for i in range(16):
        n[16 + 0x100 + i] = 0x40 + i
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_cpucopy.nes"), "wb") as f:
        f.write(n)
    # NES CPU loop ROM -> WRAM: 16 bytes from $8100 to $0300
    nw = bytearray(n)
    cw = bytes([0xA2, 0x00, 0xBD, 0x00, 0x81, 0x9D, 0x00, 0x03, 0xE8, 0xE0, 0x10, 0xD0, 0xF5, 0x4C, 0x0D, 0x80])
    nw[16:16 + 64] = bytes(64)
    nw[16:16 + len(cw)] = cw
    with open(os.path.join(out, "fix_nes_wramcopy.nes"), "wb") as f:
        f.write(nw)
    # NES chain ROM -> WRAM ($0200) -> OAM DMA
    nc = bytearray(nw)
    nc[16 + 5:16 + 8] = bytes([0x9D, 0x00, 0x02])
    nc[16 + 13:16 + 13 + 8] = bytes([0xA9, 0x02, 0x8D, 0x14, 0x40, 0x4C, 0x12, 0x80])
    with open(os.path.join(out, "fix_nes_oamchain.nes"), "wb") as f:
        f.write(nc)
    # NES CPU loop ROM -> SRAM ($6000) and ROM -> APU ($4000..)
    ns = bytearray(nw)
    ns[16 + 5:16 + 8] = bytes([0x9D, 0x00, 0x60])
    with open(os.path.join(out, "fix_nes_sramcopy.nes"), "wb") as f:
        f.write(ns)
    na = bytearray(nw)
    na[16 + 5:16 + 8] = bytes([0x9D, 0x00, 0x40])
    with open(os.path.join(out, "fix_nes_apucopy.nes"), "wb") as f:
        f.write(na)
    # NES copy siblings: the loader reads the pointer word at $8200 first; the
    # table ($8100, $8300, $8400) names the other 16-byte sources
    n2 = bytearray(n)
    code2 = bytes([0xAD, 0x00, 0x82]) + code[:-3] + bytes([0x4C, 0x1A, 0x80])
    n2[16:16 + len(code2)] = code2
    n2[16 + 0x200:16 + 0x200 + 6] = bytes([0x00, 0x81, 0x00, 0x83, 0x00, 0x84])
    with open(os.path.join(out, "fix_nes_sibling.nes"), "wb") as f:
        f.write(n2)
    # NES provenance: lda $8100 / sta $00 / lda $8101 / sta $01 / jmp ($0000);
    # the table at $8100 is ($8020, $8030, $8040), only the first is taken
    n3 = bytearray(16 + 2 * 0x4000 + 0x2000)
    n3[0:4] = b"NES\x1a"
    n3[4], n3[5] = 2, 1
    code3 = bytes([0xAD, 0x00, 0x81, 0x85, 0x00, 0xAD, 0x01, 0x81, 0x85, 0x01, 0x6C, 0x00, 0x00])
    n3[16:16 + len(code3)] = code3
    n3[16 + 0x100:16 + 0x106] = bytes([0x20, 0x80, 0x30, 0x80, 0x40, 0x80])
    for t in (0x20, 0x30, 0x40):
        n3[16 + t:16 + t + 3] = bytes([0x4C, t, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n3[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_prov.nes"), "wb") as f:
        f.write(n3)
    # NES RTS trick: ldx #0 / lda $8101,x / pha / lda $8100,x / pha / rts; the table at $8100 holds
    # (target - 1) words for $8020, $8030, $8040 and only the first is taken
    n4 = bytearray(16 + 2 * 0x4000 + 0x2000)
    n4[0:4] = b"NES\x1a"
    n4[4], n4[5] = 2, 1
    code4 = bytes([0xA2, 0x00, 0xBD, 0x01, 0x81, 0x48, 0xBD, 0x00, 0x81, 0x48, 0x60])
    n4[16:16 + len(code4)] = code4
    n4[16 + 0x100:16 + 0x106] = bytes([0x1F, 0x80, 0x2F, 0x80, 0x3F, 0x80])
    for t in (0x20, 0x30, 0x40):
        n4[16 + t:16 + t + 3] = bytes([0x4C, t, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n4[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_rts.nes"), "wb") as f:
        f.write(n4)
    # NES RTS trick with split tables: lda $8110,x / pha / lda $8100,x / pha / rts; low bytes at $8100,
    # high bytes at $8110 (not adjacent), targets - 1 for $8020, $8030, $8040, only the first is taken
    n5 = bytearray(16 + 2 * 0x4000 + 0x2000)
    n5[0:4] = b"NES\x1a"
    n5[4], n5[5] = 2, 1
    code5 = bytes([0xA2, 0x00, 0xBD, 0x10, 0x81, 0x48, 0xBD, 0x00, 0x81, 0x48, 0x60])
    n5[16:16 + len(code5)] = code5
    n5[16 + 0x100:16 + 0x103] = bytes([0x1F, 0x2F, 0x3F])
    n5[16 + 0x110:16 + 0x113] = bytes([0x80, 0x80, 0x80])
    for t in (0x20, 0x30, 0x40):
        n5[16 + t:16 + t + 3] = bytes([0x4C, t, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n5[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_rtssplit.nes"), "wb") as f:
        f.write(n5)
    # NES bank dispatch: UxROM, 4 banks; the fixed bank idles at $C000 and holds a
    # word table ($8010, $8020, $8030) at $C100; banks 0 and 1 hold code at all
    # three targets, bank 2 only at $8010, bank 3 (the fixed bank) none
    d = bytearray(16 + 4 * 0x4000)
    d[0:4] = b"NES\x1a"
    d[4], d[5], d[6] = 4, 0, 0x20
    for b, ts in ((0, (0x10, 0x20, 0x30)), (1, (0x10, 0x20, 0x30)), (2, (0x10,))):
        for t in ts:
            q = 16 + b * 0x4000 + t
            d[q:q + 3] = bytes([0x4C, t, 0x80])
    o = 16 + 3 * 0x4000
    d[o:o + 3] = bytes([0x4C, 0x00, 0xC0])
    d[o + 0x100:o + 0x106] = bytes([0x10, 0x80, 0x20, 0x80, 0x30, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = o + 0x3FFA + (v - 0xFFFA)
        d[q:q + 2] = bytes([0x00, 0xC0])
    with open(os.path.join(out, "fix_nes_dispatch.nes"), "wb") as f:
        f.write(d)
    d1 = bytearray(d)                       # same image on MMC1 (mapper 1): the dispatch scan covers it too
    d1[6] = 0x10
    with open(os.path.join(out, "fix_nes_dispatch1.nes"), "wb") as f:
        f.write(d1)
    # MMC3 dispatch: table of three $8000-range words in the fixed last 16 KiB; 8 KiB bank 0 holds code at all
    # three offsets, bank 1 only at $8010, banks 2-5 none (zero runs), banks 6-7 are the fixed pair
    m3 = bytearray(16 + 8 * 0x2000)
    m3[0:4] = b"NES\x1a"
    m3[4], m3[5], m3[6] = 4, 0, 0x40
    for bk, ts in ((0, (0x10, 0x20, 0x30)), (1, (0x10,))):
        for t in ts:
            q = 16 + bk * 0x2000 + t
            m3[q:q + 3] = bytes([0x4C, t, 0x80])
    o = 16 + 6 * 0x2000
    m3[o:o + 3] = bytes([0x4C, 0x00, 0xC0])
    m3[o + 0x100:o + 0x106] = bytes([0x10, 0x80, 0x20, 0x80, 0x30, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 8 * 0x2000 - 6 + (v - 0xFFFA)
        m3[q:q + 2] = bytes([0x00, 0xC0])
    with open(os.path.join(out, "fix_nes_dispatch4.nes"), "wb") as f:
        f.write(m3)
    # MMC3 PRG mode 1 dispatch: table of three $C000-window words (R6 under mode 1, so mode 0 cannot see them) in the
    # last 8 KiB bank ($E000); 8 KiB bank 0 holds code at all three offsets, bank 1 only at $C010
    m4 = bytearray(m3[:16 + 8 * 0x2000])
    for i in range(16, len(m4)): m4[i] = 0
    for bk, ts in ((0, (0x10, 0x20, 0x30)), (1, (0x10,))):
        for t in ts:
            q = 16 + bk * 0x2000 + t
            m4[q:q + 3] = bytes([0x4C, t, 0xC0])
    o = 16 + 7 * 0x2000
    m4[o:o + 3] = bytes([0x4C, 0x00, 0xE0])
    m4[o + 0x100:o + 0x106] = bytes([0x10, 0xC0, 0x20, 0xC0, 0x30, 0xC0])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 8 * 0x2000 - 6 + (v - 0xFFFA)
        m4[q:q + 2] = bytes([0x00, 0xE0])
    with open(os.path.join(out, "fix_nes_dispatch5.nes"), "wb") as f:
        f.write(m4)
    # MMC5 PRG mode 3 (power-on): same image as the MMC3 mode 1 fixture, but the mapper is 5; $E000 is the fixed last bank.
    m4b = bytearray(m4); m4b[6] = (m4b[6] & 0x0F) | 0x50; m4b[7] = (m4b[7] & 0x0F)
    with open(os.path.join(out, "fix_nes_dispatch8.nes"), "wb") as f:
        f.write(m4b)
    # MMC1 control mode 2 dispatch: bank 0 (fixed at $8000 in mode 2) holds a table of three $C000-slot words; bank 1 has
    # code at all three offsets, bank 2 only at $C010, bank 3 none.  Power-on is mode 3: bank 3 at $C000 jumps to bank 0.
    m5 = bytearray(16 + 4 * 0x4000)
    m5[0:4] = b"NES\x1a"
    m5[4], m5[5], m5[6] = 4, 0, 0x10
    for bk, ts in ((1, (0x10, 0x20, 0x30)), (2, (0x10,))):
        for t in ts:
            q = 16 + bk * 0x4000 + t
            m5[q:q + 3] = bytes([0x4C, t, 0xC0])
    m5[16:16 + 3] = bytes([0x4C, 0x00, 0x80])
    m5[16 + 0x100:16 + 0x106] = bytes([0x10, 0xC0, 0x20, 0xC0, 0x30, 0xC0])
    o = 16 + 3 * 0x4000
    m5[o:o + 3] = bytes([0x4C, 0x00, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = o + 0x3FFA + (v - 0xFFFA)
        m5[q:q + 2] = bytes([0x00, 0xC0])
    with open(os.path.join(out, "fix_nes_dispatch6.nes"), "wb") as f:
        f.write(m5)
    # MMC1 control mode 0 dispatch: the table (three $8000-window words) sits in 32 KiB block 0; block 1 has code at
    # all three offsets.  Power-on is mode 3 (bank 3 at $C000 jumps to itself).
    m6 = bytearray(16 + 4 * 0x4000)
    m6[0:4] = b"NES\x1a"
    m6[4], m6[5], m6[6] = 4, 0, 0x10
    for t in (0x10, 0x20, 0x30):
        q = 16 + 0x8000 + t
        m6[q:q + 3] = bytes([0x4C, t, 0x80])
    m6[16 + 0x100:16 + 0x106] = bytes([0x10, 0x80, 0x20, 0x80, 0x30, 0x80])
    o = 16 + 3 * 0x4000
    m6[o:o + 3] = bytes([0x4C, 0x00, 0xC0])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = o + 0x3FFA + (v - 0xFFFA)
        m6[q:q + 2] = bytes([0x00, 0xC0])
    with open(os.path.join(out, "fix_nes_dispatch7.nes"), "wb") as f:
        f.write(m6)
    # NES context loop: INC $10 / LDA #0 / BEQ back; every pass differs only in RAM,
    # so the exact dedup keeps all of them and a context cap closes the surplus
    k = bytearray(16 + 2 * 0x4000)
    k[0:4] = b"NES\x1a"
    k[4], k[5] = 2, 0
    k[16:16 + 6] = bytes([0xE6, 0x10, 0xA9, 0x00, 0xF0, 0xFA])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + 0x3FFA + (v - 0xFFFA)
        k[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_ctx.nes"), "wb") as f:
        f.write(k)
    # NES cross-window context loop: the main loop in the $8000 window only forks (lda #0 / beq), the RAM
    # counter is bumped by a subroutine in the $C000 window, so the loop's own window never reads RAM
    k = bytearray(16 + 2 * 0x4000)
    k[0:4] = b"NES\x1a"
    k[4], k[5] = 2, 0
    k[16:16 + 7] = bytes([0x20, 0x00, 0xC0, 0xA9, 0x00, 0xF0, 0xF9])
    k[16 + 0x4000:16 + 0x4000 + 3] = bytes([0xE6, 0x10, 0x60])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + 0x3FFA + (v - 0xFFFA)
        k[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_ctx2.nes"), "wb") as f:
        f.write(k)
    # NES jam: a KIL opcode after a short run ends the path (the 6502 has no HALT)
    q = bytearray(16 + 2 * 0x4000)
    q[0:4] = b"NES\x1a"
    q[4], q[5] = 2, 0
    q[16:16 + 4] = bytes([0xA9, 0x01, 0x02, 0xEA])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        o2 = 16 + 0x4000 + 0x3FFA + (v - 0xFFFA)
        q[o2:o2 + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_jam.nes"), "wb") as f:
        f.write(q)
    # NES static closure: jsr $8020 whose subroutine a 2-step budget never reaches
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0x20, 0x20, 0x80, 0x4C, 0x00, 0x80])
    n[16:16 + len(code)] = code
    sub = bytes([0xA9, 0x01, 0xD0, 0x02, 0xEA, 0xEA, 0x60])
    n[16 + 0x20:16 + 0x20 + len(sub)] = sub
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_static.nes"), "wb") as f:
        f.write(n)
    # NES S2 cross-window closure (UxROM): the swept subroutine at $8020 calls $C100 in the fixed bank
    n = bytearray(16 + 3 * 0x4000)
    n[0:4] = b"NES\x1a"
    n[4], n[5], n[6] = 3, 0, 0x20
    code = bytes([0x20, 0x20, 0x80, 0x4C, 0x00, 0x80])
    n[16:16 + len(code)] = code
    sub = bytes([0xA9, 0x01, 0x20, 0x00, 0xC1, 0x60])
    n[16 + 0x20:16 + 0x20 + len(sub)] = sub
    n[16 + 2 * 0x4000 + 0x100:16 + 2 * 0x4000 + 0x100 + 3] = bytes([0xA9, 0x02, 0x60])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 2 * 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_xwin.nes"), "wb") as f:
        f.write(n)
    # NES picture: palette ($0F, $30), 64 nametable tiles of tile 1 (solid colour 1), rendering on
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0xA9, 0x3F, 0x8D, 0x06, 0x20, 0xA9, 0x00, 0x8D, 0x06, 0x20,
                  0xA9, 0x0F, 0x8D, 0x07, 0x20, 0xA9, 0x30, 0x8D, 0x07, 0x20,
                  0xA9, 0x20, 0x8D, 0x06, 0x20, 0xA9, 0x00, 0x8D, 0x06, 0x20, 0xA2, 0x00,
                  0xA9, 0x01, 0x8D, 0x07, 0x20, 0xE8, 0xE0, 0x40, 0xD0, 0xF6,
                  0xA9, 0x00, 0x8D, 0x05, 0x20, 0x8D, 0x05, 0x20, 0xA9, 0x0A, 0x8D, 0x01, 0x20])
    code += bytes([0x4C, 0x00 + (16 + 0) , 0x80])
    n[16:16 + len(code)] = code
    # jump to itself (the 4C is the last instruction): patch its address
    at = len(code) - 3
    code = code[:at + 1] + bytes([at & 0xFF, 0x80])
    n[16:16 + len(code)] = code
    n[16 + 2 * 0x4000 + 16:16 + 2 * 0x4000 + 24] = bytes([0xFF] * 8)   # CHR tile 1, plane 0
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_picture.nes"), "wb") as f:
        f.write(n)
    # NES pointer table: three executed subroutines, then the table of their
    # addresses is read as data ($8100: $8040, $8050, $8060)
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0x20, 0x40, 0x80, 0x20, 0x50, 0x80, 0x20, 0x60, 0x80,
                  0xAD, 0x00, 0x81, 0xAD, 0x02, 0x81, 0xAD, 0x04, 0x81, 0x4C, 0x12, 0x80])
    n[16:16 + len(code)] = code
    for a in (0x40, 0x50, 0x60):
        n[16 + a] = 0x60
    for k, a in enumerate((0x40, 0x50, 0x60)):
        n[16 + 0x100 + 2 * k:16 + 0x100 + 2 * k + 2] = bytes([a, 0x80])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_table.nes"), "wb") as f:
        f.write(n)
    # NES MMC1 (4 x 16 KiB PRG): the same pointer table in the fixed last bank, $C100 -> $C040/$C050/$C060
    m1 = bytearray(16 + 4 * 0x4000)
    m1[0:4] = b"NES\x1a"
    m1[4], m1[5], m1[6] = 4, 0, 0x10
    o = 16 + 3 * 0x4000
    code = bytes([0x20, 0x40, 0xC0, 0x20, 0x50, 0xC0, 0x20, 0x60, 0xC0,
                  0xAD, 0x00, 0xC1, 0xAD, 0x02, 0xC1, 0xAD, 0x04, 0xC1, 0x4C, 0x12, 0xC0])
    m1[o:o + len(code)] = code
    for a in (0x40, 0x50, 0x60):
        m1[o + a] = 0x60
    for k, a in enumerate((0x40, 0x50, 0x60)):
        m1[o + 0x100 + 2 * k:o + 0x100 + 2 * k + 2] = bytes([a, 0xC0])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = o + 0x3FFA + (v - 0xFFFA)
        m1[q:q + 2] = bytes([0x00, 0xC0])
    with open(os.path.join(out, "fix_nes_mmc1table.nes"), "wb") as f:
        f.write(m1)
    # NES UxROM cross-bank pointer table: the table sits in bank 0 ($8100) and
    # its words ($8140/$8150/$8160) target code in bank 1 — the game selects
    # the target bank before the indirect jump, so no own-bank resolution
    # exists.  Bank 0 reads the table as data, bank 1 executes the targets.
    xb = bytearray(16 + 4 * 0x4000)
    xb[0:4] = b"NES\x1a"
    xb[4], xb[5], xb[6] = 4, 0, 0x20
    code = bytes([0xAD, 0x00, 0x81, 0xAD, 0x02, 0x81, 0xAD, 0x04, 0x81, 0x4C, 0x09, 0x80])
    xb[16:16 + len(code)] = code
    for k, a in enumerate((0x40, 0x50, 0x60)):
        xb[16 + 0x100 + 2 * k:16 + 0x100 + 2 * k + 2] = bytes([a, 0x81])
    o = 16 + 0x4000
    code = bytes([0x20, 0x40, 0x81, 0x20, 0x50, 0x81, 0x20, 0x60, 0x81, 0x4C, 0x09, 0x80])
    xb[o:o + len(code)] = code
    # CPU $8140/$8150/$8160 in bank 1 = bank offsets 0x140/0x150/0x160
    for a in (0x140, 0x150, 0x160):
        xb[o + a] = 0x60
    o = 16 + 3 * 0x4000
    xb[o:o + 3] = bytes([0x4C, 0x00, 0xC0])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = o + 0x3FFA + (v - 0xFFFA)
        xb[q:q + 2] = bytes([0x00, 0xC0])
    with open(os.path.join(out, "fix_nes_xbanktable.nes"), "wb") as f:
        f.write(xb)
    # NES padding slide: lda #1; jmp $8100 into a zero-filled PRG
    n = bytearray(16 + 2 * 0x4000 + 0x2000)
    n[0:4] = b"NES\x1a"
    n[4], n[5] = 2, 1
    code = bytes([0xA9, 0x01, 0x4C, 0x00, 0x81])
    n[16:16 + len(code)] = code
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = 16 + 0x4000 + (v - 0xFFFA) + 0x3FFA
        n[q:q + 2] = bytes([0x00, 0x80])
    with open(os.path.join(out, "fix_nes_slide.nes"), "wb") as f:
        f.write(n)
    # NES UxROM (4 x 16 KiB PRG, CHR-RAM): the fixed bank spins at $C000; banks 0-2
    # hold code reachable only by an explicit entry or --seed-banks
    u = bytearray(16 + 4 * 0x4000)
    u[0:4] = b"NES\x1a"
    u[4], u[5], u[6] = 4, 0, 0x20
    for b in range(3):
        c = bytes([0xA9, b + 1, 0x85, 0x10, 0x4C, 0x04, 0x80])
        u[16 + b * 0x4000:16 + b * 0x4000 + len(c)] = c
    o = 16 + 3 * 0x4000
    u[o:o + 3] = bytes([0x4C, 0x00, 0xC0])
    for v in (0xFFFA, 0xFFFC, 0xFFFE):
        q = o + 0x3FFA + (v - 0xFFFA)
        u[q:q + 2] = bytes([0x00, 0xC0])
    with open(os.path.join(out, "fix_nes_uxrom.nes"), "wb") as f:
        f.write(u)
    # PC Engine 16 KiB HuCard (same program as test_pce): MPR setup, WRAM branch, VDC write
    p = bytearray(0x4000)
    code = bytes([0x78, 0xD4, 0xA9, 0xFF, 0x53, 0x01, 0xA9, 0xF8, 0x53, 0x02, 0xA9, 0x01, 0x53, 0x04,
                  0xAD, 0x00, 0x20, 0xD0, 0x05, 0xAD, 0x00, 0x40, 0x80, 0x03, 0xAD, 0x08, 0x40,
                  0x03, 0x02, 0xAD, 0x10, 0x40, 0x8D, 0x02, 0x00, 0x80, 0xFE])
    p[0:len(code)] = code
    for i in range(0x20):
        p[0x2000 + i] = 0x40 + i
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_branch.pce"), "wb") as f:
        f.write(p)
    # PC Engine VDC vblank interrupt: IRQ1 unmasked, CLI, spin; the handler at $E040 acknowledges and counts
    p = bytearray(0x4000)
    code = bytes([0x78, 0xD4, 0xA9, 0xFF, 0x53, 0x01, 0xA9, 0xF8, 0x53, 0x02,
                  0x03, 0x05, 0x13, 0x08, 0x23, 0x00, 0xA9, 0x00, 0x8D, 0x02, 0x14, 0x58, 0x80, 0xFE])
    p[0:len(code)] = code
    p[0x40:0x46] = bytes([0xAD, 0x02, 0x00, 0xE6, 0x00, 0x40])
    for v in (0x1FF6, 0x1FF8, 0x1FFA, 0x1FFC):
        p[v], p[v + 1] = 0x40, 0xE0
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_irq.pce"), "wb") as f:
        f.write(p)
    # PC Engine: writes to the CD-ROM2 interface ($180D ADPCM, $1800 CD) through the hardware page
    p = bytearray(0x4000)
    code = bytes([0x78, 0xD4, 0xA9, 0xFF, 0x53, 0x01, 0xA9, 0x00, 0x8D, 0x0D, 0x18, 0x8D, 0x0E, 0x18,
                  0x8D, 0x00, 0x18, 0x80, 0xFE])
    p[0:len(code)] = code
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_adpcm.pce"), "wb") as f:
        f.write(p)
    # PC Engine: SuperGrafx VPC ($0008) and second VDC ($0010) writes
    p = bytearray(0x4000)
    code = bytes([0x78, 0xD4, 0xA9, 0xFF, 0x53, 0x01, 0xA9, 0x00, 0x8D, 0x08, 0x00, 0x8D, 0x10, 0x00,
                  0x8D, 0x12, 0x00, 0x80, 0xFE])
    p[0:len(code)] = code
    p[0x1FFE], p[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_sgx.pce"), "wb") as f:
        f.write(p)
    # PC Engine padding slide: LDA #1 ; JMP $E020 into a zero-filled run
    w = bytearray(0x4000)
    w[0:5] = bytes([0xA9, 0x01, 0x4C, 0x20, 0xE0])
    w[0x1FFE], w[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_slide.pce"), "wb") as f:
        f.write(w)
    # PC Engine context loop: WRAM at MPR1, INC zp / LDA #0 / BEQ back; only the RAM differs
    z = bytearray(0x4000)
    z[0:11] = bytes([0x78, 0xA9, 0xF8, 0x53, 0x02, 0xE6, 0x10, 0xA9, 0x00, 0xF0, 0xFA])
    z[0x1FFE], z[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_ctx.pce"), "wb") as f:
        f.write(z)
    # PC Engine copy siblings: reads a table word, block-moves 32 bytes from $E200 to the VDC;
    # the table ($E100) also names $F000 and $F800 (32-byte streams never copied, far apart)
    g = bytearray(0x4000)
    code = bytes([0x78, 0xD4, 0xA9, 0xFF, 0x53, 0x01, 0xAD, 0x00, 0xE1, 0xAD, 0x01, 0xE1,
                  0xE3, 0x00, 0xE2, 0x02, 0x00, 0x20, 0x00, 0x80, 0xFE])
    g[0:len(code)] = code
    g[0x100:0x106] = bytes([0x00, 0xE2, 0x00, 0xF0, 0x00, 0xF8])
    for t, base in ((0x200, 0x11), (0x1000, 0x41), (0x1800, 0x71)):
        for k in range(32):
            g[t + k] = base + k * 3
    g[0x1FFE], g[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_sibling.pce"), "wb") as f:
        f.write(g)
    # PC Engine indirect jumps: JMP ($E100) then LDX #2 ; JMP ($E100,X), two distinct targets
    ij = bytearray(0x4000)
    ij[0:3] = bytes([0x6C, 0x00, 0xE1])
    ij[8:13] = bytes([0xA2, 0x02, 0x7C, 0x00, 0xE1])
    ij[0x10:0x12] = bytes([0x80, 0xFE])
    ij[0x100:0x104] = bytes([0x08, 0xE0, 0x10, 0xE0])
    ij[0x1FFE], ij[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_ind.pce"), "wb") as f:
        f.write(ij)
    # PC Engine dispatch table: never read, three words naming code under window $E000
    dt = bytearray(0x4000)
    dt[0:2] = bytes([0x80, 0xFE])
    dt[0x300:0x306] = bytes([0x40, 0xE0, 0x60, 0xE0, 0x80, 0xE0])
    for off in (0x40, 0x60, 0x80):
        dt[off:off + 4] = bytes([0xA9, 0x01, 0x80, 0xFE])
    dt[0x1FFE], dt[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_disp.pce"), "wb") as f:
        f.write(dt)
    # PC Engine provenance: pointer loaded from a ROM table into zero page, then JMP ($2020)
    pv = bytearray(0x4000)
    code = bytes([0xA9, 0xF8, 0x53, 0x02, 0xAD, 0x00, 0xE1, 0x85, 0x20, 0xAD, 0x01, 0xE1, 0x85, 0x21, 0x6C, 0x20, 0x20])
    pv[0:len(code)] = code
    pv[0x20:0x22] = bytes([0x80, 0xFE])
    pv[0x100:0x106] = bytes([0x20, 0xE0, 0x40, 0xE0, 0x00, 0x00])   # second word: a neighbour in the same table
    pv[0x40:0x44] = bytes([0xA9, 0x01, 0x80, 0xFE])
    pv[0x1FFE], pv[0x1FFF] = 0x00, 0xE0
    with open(os.path.join(out, "fix_pce_prov.pce"), "wb") as f:
        f.write(pv)

def build_movies(out):
    # generic BizHawk reader fixtures: a button-only core and an analog (N64-like) core, plus a variant of the first
    import zipfile
    def bk2(name, platform, core, key, rows, sync=True):
        with zipfile.ZipFile(os.path.join(out, name), "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("Header.txt", "MovieVersion BizHawk v2.0.0\nPlatform %s\nGameName Fixture\nCore %s\nSHA1 0123456789ABCDEF0123456789ABCDEF01234567\nrerecordCount 7\n" % (platform, core))
            z.writestr("Input Log.txt", "[Input]\nLogKey:%s\n%s\n[/Input]\n" % (key, "\n".join(rows)))
            if sync: z.writestr("SyncSettings.json", "{}")
    key = "#Reset|Power|#P1 Up|P1 Down|P1 A"
    bk2("fix_bz_a.bk2", "NES", "NesHawk", key, ["|..|...|", "|..|U..|", "|.P|..A|", "|..|...|"])
    bk2("fix_bz_b.bk2", "NES", "QuickNES", key, ["|..|...|", "|..|U..|", "|.P|.DA|", "|..|...|"])
    bk2("fix_bz_axis.bk2", "N64", "Mupen64Plus", "#P1 A|P1 B|#P1 X Axis|P1 Y Axis", ["|..|   0,   0|", "|A.|  12, -34|", "|.B| 127,-128|"])

def build_gp32(out):
    # GP32 applications (GXB layout: branch, SDRAM base, section limits), hand
    # assembled ARM and Thumb.
    import struct
    base = 0x0c000000
    ldr_pc = lambda rd, at, lit: 0xe59f0000 | rd << 12 | (lit - at - 8)
    jump = lambda op, at, to: op | ((to - at - 8) >> 2 & 0xffffff)
    def gxb(name, words):
        size = 0x1c + 4 * len(words)
        head = [jump(0xea000000, 0, 0x1c), base] + [base + size] * 5
        with open(os.path.join(out, name), "wb") as f:
            f.write(struct.pack("<%dI" % (7 + len(words)), *(head + words)))

    # fix_gp32_branch: a pad-dependent branch, a computed jump through a table
    # and a call into Thumb code.  Offsets are listed on the left.
    gxb("fix_gp32_branch.gxb", [
        ldr_pc(1, 0x1c, 0x68),          # 1c ldr r1, =PEDAT
        0xe5910000,                     # 20 ldr r0, [r1]
        0xe3100c01,                     # 24 tst r0, #0x100
        jump(0x0a000000, 0x28, 0x34),   # 28 beq 34
        0xe2833001,                     # 2c add r3, r3, #1
        jump(0xea000000, 0x30, 0x38),   # 30 b 38
        0xe2833002,                     # 34 add r3, r3, #2
        0xe2002001,                     # 38 and r2, r0, #1
        0xe79ff102,                     # 3c ldr pc, [pc, r2, lsl #2]
        0xe1a00000,                     # 40 nop
        base + 0x4c, base + 0x54,       # 44 the table
        0xe2833004,                     # 4c add r3, r3, #4
        jump(0xea000000, 0x50, 0x58),   # 50 b 58
        0xe2833008,                     # 54 add r3, r3, #8
        ldr_pc(4, 0x58, 0x6c),          # 58 ldr r4, =thumb
        0xe1a0e00f,                     # 5c mov lr, pc
        0xe12fff14,                     # 60 bx r4
        jump(0xea000000, 0x64, 0x1c),   # 64 b 1c
        0x15600030, base + 0x70 + 1,    # 68 literals
        0x47702001,                     # 70 movs r0, #1 ; bx lr
    ])

    # fix_gp32_unpack: a stub that spins longer than the probe window, copies a
    # routine past the loaded file and jumps there; the routine then wipes the
    # stub, as unpackers do.
    routine = [0xe2800001] * 1200 + [     # add r0, r0, #1
        0xe3a01503,                       # mov r1, #0x00c00000
        0xe2811303,                       # add r1, r1, #0x0c000000
        0xe2811020,                       # add r1, r1, #0x20
        0xe3a02000,                       # mov r2, #0
        0xe5812000,                       # str r2, [r1]   (wipes the stub's second word at 0x20)
        0xeafffffe]                       # b .
    routine[1200:1203] = [0xe3a01303, 0xe2811020, 0xe1a00000]   # mov r1, #0x0c000000 ; add r1, r1, #0x20 ; nop
    stub = [
        ldr_pc(0, 0x1c, 0x64),          # 1c ldr r0, =spins
        *[0xe1a00000] * 6,              # 20 nop x 6 (many instructions, few loop visits)
        0xe2500001,                     # 38 subs r0, r0, #1
        jump(0x1a000000, 0x3c, 0x20),   # 3c bne 20
        ldr_pc(1, 0x40, 0x68),          # 40 ldr r1, =source
        ldr_pc(2, 0x44, 0x6c),          # 44 ldr r2, =destination
        ldr_pc(3, 0x48, 0x70),          # 48 ldr r3, =words
        0xe4914004,                     # 4c ldr r4, [r1], #4
        0xe4824004,                     # 50 str r4, [r2], #4
        0xe2533001,                     # 54 subs r3, r3, #1
        jump(0x1a000000, 0x58, 0x4c),   # 58 bne 4c
        ldr_pc(5, 0x5c, 0x6c),          # 5c ldr r5, =destination
        0xe12fff15,                     # 60 bx r5
        3000000, base + 0x74, base + 0x100000, len(routine),
    ]
    gxb("fix_gp32_unpack.gxb", stub + routine)

def build_dos(out):
    import struct

    # mov ax, relocated segment; xor cx,cx; jz taken; mov bx,1111h;
    # taken: inc ax; mov ax,4c00h; int 21h.
    code = bytes.fromhex("b8 00 00 31 c9 74 03 bb 11 11 40 b8 00 4c cd 21")
    header = struct.pack("<14H", 0x5A4D, 32 + len(code), 1, 1, 2, 0x100,
                         0xFFFF, 0, 0x1000, 0, 0, 0, 28, 0)
    with open(os.path.join(out, "fix_dos.exe"), "wb") as target:
        target.write(header + struct.pack("<HH", 1, 0) + code + b"LE trailer")


def build_saturn(out):
    import struct

    def write(name, data):
        with open(os.path.join(out, name), "wb") as target:
            target.write(data)

    base = 0x06004000
    code = bytearray(0x180)

    def words(offset, *instructions):
        struct.pack_into(">" + "H" * len(instructions), code, offset, *instructions)

    # CLRT; BF/S to $20; MOV.L @(PC+64),R1 in the delay slot.
    # The slot obtains a different indirect target for each branch outcome.
    words(0, 0x0008, 0x8f0d, 0xd110, 0x412b, 0x0009)
    words(0x20, 0x412b, 0x0009)
    struct.pack_into(">I", code, 0x48, base + 0x120)
    struct.pack_into(">I", code, 0x60, base + 0x100)
    # Write TVMD through its cache-through alias, copy a literal to VRAM,
    # then copy SLEEP/NOP to WRAM and execute it.
    words(0x100, 0xd20b, 0xe07f, 0x2201, 0xd10b, 0xd30b, 0x2132,
          0xd10b, 0xd30c, 0x2132, 0x412b, 0x0009)
    words(0x120, 0xe02a, 0x001b)
    struct.pack_into(">IIIII", code, 0x130, 0x25f80000, 0x05e00000,
                     0x12345678, 0x06008000, 0x001b0009)
    write("fix_saturn.bin", code)

    sector = 2048
    disc = bytearray(24 * sector)
    disc[:16] = b"SEGA SEGASATURN "
    disc[0x60:0xd0] = b"SATURN FIXTURE".ljust(0x70, b" ")
    struct.pack_into(">I", disc, 0xe0, 0x1000)
    struct.pack_into(">I", disc, 0xf0, base)
    struct.pack_into(">HHHHI", disc, 0xe00, 0xd101, 0x412b, 0x0009, 0x0009, base)

    def record(at, lba, size, flags, name):
        length = 33 + len(name) + (len(name) % 2 == 0)
        disc[at] = length
        struct.pack_into("<I", disc, at + 2, lba)
        struct.pack_into(">I", disc, at + 6, lba)
        struct.pack_into("<I", disc, at + 10, size)
        struct.pack_into(">I", disc, at + 14, size)
        disc[at + 25] = flags
        disc[at + 32] = len(name)
        disc[at + 33:at + 33 + len(name)] = name
        return length

    pvd = 16 * sector
    disc[pvd:pvd+7] = b"\x01CD001\x01"
    record(pvd + 156, 20, sector, 2, b"\0")
    offset = 20 * sector
    offset += record(offset, 20, sector, 2, b"\0")
    offset += record(offset, 20, sector, 2, b"\1")
    record(offset, 21, len(code), 0, b"BOOT.BIN;1")
    disc[21 * sector:21 * sector + len(code)] = code
    write("fix_saturn.iso", disc)
    raw = bytearray()
    for i in range(0, len(disc), sector):
        raw.extend(b"\0" + b"\xff" * 10 + b"\0\0\0\0\1")
        raw.extend(disc[i:i + sector])
        raw.extend(bytes(288))
    write("fix_saturn_raw.bin", raw)


if __name__ == "__main__":
    build_saturn(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_dos(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_gp32(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_ngp(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_nes_pce(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_z80_family(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_movies(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_md_z80(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_md_techniques(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_techniques_8bit(sys.argv[1] if len(sys.argv) > 1 else ".")
    build_md(sys.argv[1] if len(sys.argv) > 1 else ".")
    build(sys.argv[1] if len(sys.argv) > 1 else ".")
