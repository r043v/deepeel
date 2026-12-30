import os
import struct
import sys

from .common import *  # noqa: F401,F403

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
    for named in range(2):
        buttons = "CBA" if named else "ABC"
        key = "LogKey:#Power|Reset|#P1 Up|P1 Down|P1 Left|P1 Right|P1 C|P1 B|P1 A|P1 Start|\n" if named else ""
        rows = "".join("|..|...." + "." * i + b + "." * (2-i) + ".|........|\n"
                       for b in "ABC" for i in [buttons.index(b)])
        with zipfile.ZipFile(os.path.join(out, f"fix_md_buttons{named}.bk2"), "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("Header.txt", "MovieVersion BizHawk v2.0\nPlatform GEN\n")
            z.writestr("Input Log.txt", "[Input]\n" + key + rows + "[/Input]\n")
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


# ---- SSF2 mapper: two 512 KiB banks behind the same window (68000 plan, step M1) ----------
SSF2_WINDOW = 0x280000                              # window 5, selected at $A130FB
SSF2_BANK_A, SSF2_BANK_B = 5 << 19, 9 << 19         # ROM offsets: the reset view, and one past 4 MiB
SSF2_LOG = (0xA001, 0xB001, 0xA001, 0xA002, 0xB002, 0xB004, 0xB005, 0x0EE2, 0x0EE2)


def md_ssf2_program():
    """(ROM, address after the passing STOP, instructions the program runs from bank B)"""
    r = md_rom(0x500000)

    def asm(at, *words):
        for w in words:
            r[at:at + 2] = (w & 0xFFFF).to_bytes(2, "big")
            at += 2
        return at

    hi, lo = (lambda v: (v >> 16) & 0xFFFF), (lambda v: v & 0xFFFF)
    select = lambda at, bank: asm(at, 0x13FC, bank, 0x00A1, 0x30FB)          # MOVE.B #bank,$A130FB
    call = lambda at, to: asm(at, 0x4EB9, hi(to), lo(to))                    # JSR abs.l
    vdp = lambda at, word: asm(at, 0x33FC, word, 0x00C0, 0x0004)             # MOVE.W #word,$C00004
    command = lambda at, v: asm(at, 0x23FC, hi(v), lo(v), 0x00C0, 0x0004)    # MOVE.L #v,$C00004

    pc = asm(0x200, 0x46FC, 0x2700)                                          # MOVE.W #$2700,SR
    # run, with bank A mapped, what follows each switch in bank A: the translation then
    # holds it, and only the bank check keeps the program from running on into it
    pc = asm(pc, 0x41F9, 0x00FF, 0x0800)                                     # LEA $FF0800,A0 (scratch)
    for at in (0x10C, 0x208, 0x308):
        pc = call(pc, SSF2_WINDOW + at)
    pc = asm(pc, 0x41F9, 0x00FF, 0x0000)                                     # LEA $FF0000,A0
    pc = call(pc, SSF2_WINDOW)                                               # A
    pc = select(pc, 9)
    pc = call(pc, SSF2_WINDOW)                                               # B
    pc = select(pc, 5)
    pc = call(pc, SSF2_WINDOW)                                               # A again
    pc = call(pc, SSF2_WINDOW + 0x100)                                       # A switches to B, falls through into B
    pc = select(pc, 5)
    pc = call(pc, SSF2_WINDOW + 0x200)                                       # A switches to B before its RTS
    pc = select(pc, 5)
    pc = call(pc, SSF2_WINDOW + 0x300)                                       # A switches to B before a branch
    # bank B is mapped: a data read, then a VDP DMA of one word into CRAM, read back
    pc = asm(pc, 0x30F9, hi(SSF2_WINDOW + 0x400), lo(SSF2_WINDOW + 0x400))   # MOVE.W abs.l,(A0)+
    for word in (0x8F02, 0x8114, 0x9301, 0x9400, 0x9500, 0x9602, 0x9714):    # DMA of 1 word from $280400
        pc = vdp(pc, word)
    pc = command(pc, 0xC0000080)
    pc = command(pc, 0x00000020)                                             # CRAM read
    pc = asm(pc, 0x30F9, 0x00C0, 0x0000)                                     # MOVE.W $C00000,(A0)+
    fails = []
    for i, word in enumerate(SSF2_LOG):
        pc = asm(pc, 0x0C79, word, 0x00FF, 2 * i)                            # CMPI.W
        fails.append(pc)
        pc = asm(pc, 0x6600, 0)                                              # BNE.W fail
    pc = asm(pc, 0x4E72, 0x2700)                                             # STOP: passed
    passed = pc
    for at in fails:
        asm(at + 2, pc - (at + 2))
    asm(pc, 0x4E72, 0x2700)                                                  # STOP: failed

    log = lambda at, word: asm(at, 0x30FC, word)                             # MOVE.W #word,(A0)+
    rts = lambda at: asm(at, 0x4E75)
    for base, word in ((SSF2_BANK_A, 0xA001), (SSF2_BANK_B, 0xB001)):
        rts(log(base, word))
    at = select(log(SSF2_BANK_A + 0x100, 0xA002), 9)
    rts(log(at, 0xDEAD))
    at = select(log(SSF2_BANK_B + 0x100, 0xDEAD), 9)
    rts(log(at, 0xB002))
    rts(select(SSF2_BANK_A + 0x200, 9))
    rts(log(SSF2_BANK_B + 0x208, 0xB004))
    at = select(SSF2_BANK_A + 0x300, 9)
    asm(at, 0x6006)                                                          # BRA.S +$310
    rts(SSF2_BANK_A + 0x310)
    rts(log(SSF2_BANK_B + 0x308, 0xB005))
    asm(SSF2_BANK_A + 0x400, 0x0A42)
    asm(SSF2_BANK_B + 0x400, 0x0EE2)
    return r, passed, 8


def build_md_ssf2(out):
    save_md(out, "fix_md_ssf2", md_ssf2_program()[0])


# ---- 68000 code copied to work RAM, patched and restored (68000 plan, step M2) ------------
WRAM_SOURCE, WRAM_CODE = 0x400, 0xFF8000            # the routine in ROM, its copy
WRAM_LOG = (0xC001, 0xC002, 0xC001)                 # original, extension word patched, restored
WRAM_INSNS = 3                                      # instructions of the routine, run once per log word


def md_wram_program():
    """(ROM, address after the passing STOP)"""
    r = md_rom()

    def asm(at, *words):
        for w in words:
            r[at:at + 2] = (w & 0xFFFF).to_bytes(2, "big")
            at += 2
        return at

    asm(WRAM_SOURCE, 0x303C, WRAM_LOG[0], 0x30C0, 0x4E75)    # MOVE.W #$C001,D0; MOVE.W D0,(A0)+; RTS
    pc = asm(0x200, 0x46FC, 0x2700)                          # MOVE.W #$2700,SR
    pc = asm(pc, 0x43F9, 0x0000, WRAM_SOURCE)                # LEA source,A1
    pc = asm(pc, 0x45F9, 0x00FF, WRAM_CODE & 0xFFFF)         # LEA copy,A2
    pc = asm(pc, 0x7203)                                     # MOVEQ #3,D1
    pc = asm(pc, 0x34D9, 0x51C9, 0xFFFC)                     # MOVE.W (A1)+,(A2)+; DBF D1
    pc = asm(pc, 0x41F9, 0x00FF, 0x0000)                     # LEA $FF0000,A0
    run = lambda at: asm(at, 0x4EB9, 0x00FF, WRAM_CODE & 0xFFFF)                  # JSR copy
    patch = lambda at, word: asm(at, 0x33FC, word, 0x00FF, (WRAM_CODE & 0xFFFF) + 2)  # MOVE.W #word,copy+2
    pc = run(pc)
    pc = run(patch(pc, WRAM_LOG[1]))
    pc = run(patch(pc, WRAM_LOG[2]))
    fails = []
    for i, word in enumerate(WRAM_LOG):
        pc = asm(pc, 0x0C79, word, 0x00FF, 2 * i)            # CMPI.W
        fails.append(pc)
        pc = asm(pc, 0x6600, 0)                              # BNE.W fail
    pc = asm(pc, 0x4E72, 0x2700)                             # STOP: passed
    passed = pc
    for at in fails:
        asm(at + 2, pc - (at + 2))
    asm(pc, 0x4E72, 0x2700)                                  # STOP: failed
    return r, passed


def build_md_wram(out):
    save_md(out, "fix_md_wram", md_wram_program()[0])
