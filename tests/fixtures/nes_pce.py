import os
import struct
import sys

from .common import *  # noqa: F401,F403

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
        0xA9, 0x40, 0x8D, 0x17, 0x40,  # $8000: lda #$40; sta $4017 (no APU IRQ)
        0xA9, 0x18, 0x8D, 0x01, 0x20,  # $8005: lda #$18; sta $2001 (the counter needs A12)
        0x8D, 0x00, 0xA0,              # $800A: sta $A000 ($18: vertical mirroring)
        0x58,                          # $800D: cli (the 6502 boots with I set)
        0xA9, 0x02, 0x8D, 0x00, 0xC0,  # $800E: lda #2; sta $C000 (latch = 2 lines)
        0x8D, 0x01, 0xC0,              # $8013: sta $C001 (reload now)
        0x8D, 0x01, 0xE0,              # $8016: sta $E001 (enable)
        0xAD, 0x02, 0x20,              # $8019: lda $2002 (spin)
        0x4C, 0x19, 0x80,              # $801C: jmp $8019
        0xEA,                          # $801F: padding
        0x8D, 0x00, 0xE0,              # $8020: sta $E000 (the handler: ack)
        0x8D, 0x01, 0xE0,              # sta $E001
        0xE6, 0x10, 0x40,              # inc $10; rti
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
