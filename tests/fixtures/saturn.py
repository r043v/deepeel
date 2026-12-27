import os
import struct
import sys

from .common import *  # noqa: F401,F403

def build_saturn(out):
    import struct

    def write(name, data):
        with open(os.path.join(out, name), "wb") as target:
            target.write(data)

    base = 0x06004000
    # R2 = 1, R3 = 2, CMP/HI R3,R2, SHLL2 R2, MOVA table,R0,
    # MOV.L @(R0,R2),R1, JMP @R1, NOP. The fourth pointer is outside the bound.
    table = bytearray(0x100)
    struct.pack_into(">8H", table, 0, 0xe201, 0xe302, 0x3236, 0x4208,
                     0xc70d, 0x012e, 0x412b, 0x0009)
    for i, offset in enumerate((0x80, 0xa0, 0xc0, 0xe0)):
        struct.pack_into(">I", table, 0x40 + 4 * i, base + offset)
        struct.pack_into(">HH", table, offset, 0xaffe, 0x0009)
    write("fix_saturn_table.bin", table)

    # BRA to the switch. SHLL scales the index by two, MOVA points at BRAF PC + 4.
    table = bytearray(0x100)
    struct.pack_into(">HH", table, 0, 0xa046, 0x0009)
    struct.pack_into(">8H", table, 0x90, 0xe201, 0xe302, 0x3236, 0x4200,
                     0xc701, 0x012d, 0x0123, 0x0009)
    for i, offset in enumerate((0x80, 0x20, 0xc0, 0xe0)):
        struct.pack_into(">h", table, 0xa0 + 2 * i, offset - 0xa0)
        struct.pack_into(">HH", table, offset, 0xaffe, 0x0009)
    write("fix_saturn_braf.bin", table)

    # Only the entry loop runs. Three identical routines differ by their context.
    roots = bytearray(0x100)
    struct.pack_into(">HH", roots, 0, 0xaffe, 0x0009)
    struct.pack_into(">HH", roots, 0x1c, 0x000b, 0x0009)  # RTS; NOP
    for offset in (0x20, 0x40, 0x60):
        # STS.L PR,@-R15; LDS.L @R15+,PR; RTS; NOP
        struct.pack_into(">4H", roots, offset, 0x4f22, 0x4f26, 0x000b, 0x0009)
    struct.pack_into(">I", roots, 0x80, base + 0x60)
    write("fix_saturn_roots.bin", roots)

    # MOVA target,R0; MOV #9,R1; MOV.W R1,@R0; BRA target-2; NOP.
    # Both bytes of MOV #7,R2 become NOP before the first fetch.
    wram = bytearray(0x100)
    struct.pack_into(">5H", wram, 0, 0xc707, 0xe109, 0x2011, 0xa00a, 0x0009)
    struct.pack_into(">4H", wram, 0x1e, 0x0009, 0xe207, 0xaffe, 0x0009)
    write("fix_saturn_wram.bin", wram)
    struct.pack_into(">H", wram, 4, 0x0009)  # No store in the control run.
    write("fix_saturn_intact.bin", wram)

    def wram_variant(name, code, stores, target):
        image = bytearray(0x100)
        struct.pack_into(">" + "H" * len(code), image, 0, *code)
        struct.pack_into(">4H", image, 0x1e, 0x0009, target, 0xaffe, 0x0009)
        write("fix_saturn_" + name + ".bin", image)
        for at in stores:
            struct.pack_into(">H", image, at, 0x0009)
        write("fix_saturn_" + name + "_intact.bin", image)

    # MOV.B writes 0x00 to the high byte of MOV #9,R2 at 0x20 (it becomes NOP).
    wram_variant("wram_hi",
                 [0xc707, 0xe100, 0x2010, 0xa00a, 0x0009], [4], 0xe209)
    # MOV.B writes 0x09 to the low byte of MOV #7,R2 at 0x20 (it becomes MOV #9,R2).
    wram_variant("wram_lo",
                 [0xc707, 0xe109, 0x7001, 0x2010, 0xa009, 0x0009], [6], 0xe207)
    # MOV.B overwrites the high byte then the low byte of MOV #7,R2 (it becomes NOP).
    wram_variant("wram_bytes",
                 [0xc707, 0xe100, 0x2010, 0xe109, 0x7001, 0x2010, 0xa007, 0x0009],
                 [4, 10], 0xe207)
    # MOV.B rewrites both bytes of MOV #7,R2 with their identical values through a literal.
    same = bytearray(0x100)
    struct.pack_into(">8H", same, 0, 0xc707, 0xd103, 0x2010, 0xd103,
                     0x7001, 0x2010, 0xa007, 0x0009)
    struct.pack_into(">II", same, 0x10, 0xe2, 0x07)
    struct.pack_into(">4H", same, 0x1e, 0x0009, 0xe207, 0xaffe, 0x0009)
    write("fix_saturn_wram_same.bin", same)
    for at in (4, 10):
        struct.pack_into(">H", same, at, 0x0009)
    write("fix_saturn_wram_same_intact.bin", same)

    # Three T=0 BT branches queue forced arms at 0x20, 0x40 and 0x60; the natural
    # path jumps to the common sleep at 0x80. Every path ends in SLEEP.
    frontier = bytearray(0x100)
    struct.pack_into(">8H", frontier, 0, 0x0008, 0x890d, 0x0008, 0x891b,
                     0x0008, 0x8929, 0xa038, 0x0009)
    struct.pack_into(">3H", frontier, 0x20, 0xe101, 0xa02d, 0x0009)
    struct.pack_into(">3H", frontier, 0x40, 0xe102, 0xa01d, 0x0009)
    struct.pack_into(">3H", frontier, 0x60, 0xe103, 0xa00d, 0x0009)
    struct.pack_into(">2H", frontier, 0x80, 0xe209, 0x001b)
    write("fix_saturn_frontier.bin", frontier)

    # MOV.W @R1,R0; mask TVSTAT, then jump to base + 0x40 + 4 * (R0 & 15).
    probe = bytearray(0x80)
    struct.pack_into(">8HII", probe, 0, 0xd103, 0x6011, 0xc90f, 0x4008,
                     0xd102, 0x301c, 0x402b, 0x0009, 0x25f80004, base + 0x40)
    for offset in range(0x40, 0x80, 4):
        struct.pack_into(">HH", probe, offset, 0xaffe, 0x0009)  # BRA self; NOP
    write("fix_saturn_tvstat.bin", probe)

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
    # CLRT; BF/S to offset 0x10; MOV #1,R0 in the shared slot. Both arms end locally.
    write("fix_saturn_delay.bin", struct.pack(">10H", 0x0008, 0x8f05, 0xe001,
                                               0xe102, 0x001b, 0, 0, 0, 0xe103, 0x001b))

    # Two NOP streams, then two handlers: ADD, RTE, ADD in the slot.
    irq = bytearray(b"\x00\x09" * 256)
    for offset in (0x80, 0x100):
        struct.pack_into(">H", irq, offset - 2, 0x001b)
    for offset in (0x120, 0x140):
        struct.pack_into(">3H", irq, offset, 0x7101, 0x002b, 0x7201)
    write("fix_saturn_irq.bin", irq)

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
    # One stored pregap sector, then an XA Form 1 sector with distinct payload boundaries.
    xa = bytearray(2 * 2352)
    xa[2352 + 15:2352 + 24] = bytes([2] + [1, 0, 8, 0] * 2)
    xa[2352 + 24:2352 + 24 + 2048] = bytes(range(256)) * 8
    write("fix_saturn_xa.bin", xa)
    write("fix_saturn_joined.bin", raw + xa)
    for split in (True, False):
        name = "raw" if split else "joined"
        cue = f'FILE "fix_saturn_{name}.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n'
        if split:
            cue += 'FILE "fix_saturn_xa.bin" BINARY\n'
        start = 0 if split else len(raw) // 2352
        cue += f"  TRACK 02 MODE2/2352\n    INDEX 00 00:00:{start:02}\n    INDEX 01 00:00:{start+1:02}\n"
        write(f"fix_saturn_{name}.cue", cue.encode())


def build_saturn_cd(out):
    """A boot program that reads a data sector through the CD block, copies it to WRAM and runs it."""
    base = 0x06004000
    sector = 2048
    prog = []      # (kind, value): ("w", opcode) or ("lit", n, value)
    pool = []

    def w(op):
        prog.append(op)

    def lit(n, value):
        pool.append(value)
        prog.append(("lit", n, len(pool) - 1))

    def command(cr1, cr2, cr3, cr4):
        # CR1..CR4 sit 4 bytes apart; R4 points at CR1.  R0 carries each 16-bit value.
        for k, value in enumerate((cr1, cr2, cr3, cr4)):
            lit(0, value)
            w(0x8100 | (4 << 4) | (k * 2))          # MOV.W R0,@(k*2,R4)

        poll = len(prog)
        w(0x6031)                                  # MOV.W @R3,R0
        w(0xc801)                                  # TST #1,R0 (CMOK)
        prog.append(("bt", poll))                   # BT while CMOK is clear

    lit(3, 0x25890008)
    lit(4, 0x25890018)
    command(0x0400, 0, 0, 0)                       # Initialize CD System
    command(0x1080, 172, 0, 1)                     # Play Disc: FAD 172 (sector 22), one sector
    poll = len(prog)
    w(0x6031)                                      # MOV.W @R3,R0
    w(0xc804)                                      # TST #4,R0 (CSCT: the sector crossed into the buffer)
    prog.append(("bt", poll))                      # BT while no sector has arrived (the drive seek runs first)
    command(0x6100, 0, 0, 1)                       # Get Sector Data: buffer position 0, one sector
    poll = len(prog)
    w(0x6031)                                      # MOV.W @R3,R0
    w(0xc802)                                      # TST #2,R0 (DRDY: the transfer is armed, the port delivers)
    prog.append(("bt", poll))                      # BT while DRDY is clear
    lit(5, 0x25818000)                             # data transfer register
    lit(6, 0x06008000)                             # copy destination
    w(0xe704)                                      # MOV #4,R7
    loop = len(prog)
    w(0x6052 | (5 << 4))                           # MOV.L @R5,R0
    w(0x2602)                                      # MOV.L R0,@R6
    w(0x7604)                                      # ADD #4,R6
    w(0x4710)                                      # DT R7
    w(("bf", loop))                                # BF loop
    command(0x0600, 0, 0, 0)                       # End Data Transfer
    lit(1, 0x06008000)
    w(0x410b)                                      # JSR @R1
    w(0x0009)
    w(0xaffc)                                      # BRA to itself: keep running (the drive timing must not decide the test)

    # assemble: the pool follows the code, 4-byte aligned
    size = len(prog) * 2
    pool_at = (size + 3) & ~3
    code = bytearray(pool_at + len(pool) * 4)
    for i, item in enumerate(prog):
        at = i * 2
        if isinstance(item, int):
            op = item
        elif item[0] == "lit":
            target = pool_at + item[2] * 4
            disp = (target - ((at + 4) & ~3)) // 4
            assert 0 <= disp < 256
            op = 0xd000 | (item[1] << 8) | disp
        else:
            disp = (item[1] * 2 - (at + 4)) // 2
            op = (0x8900 if item[0] == "bt" else 0x8b00) | (disp & 0xff)
        struct.pack_into(">H", code, at, op)
    for i, value in enumerate(pool):
        struct.pack_into(">I", code, pool_at + i * 4, value)

    disc = bytearray(27 * sector)
    disc[:16] = b"SEGA SEGASATURN "
    disc[0x60:0xd0] = b"SATURN CD FIXTURE".ljust(0x70, b" ")
    struct.pack_into(">I", disc, 0xe0, 0x1000)
    struct.pack_into(">I", disc, 0xf0, base)
    struct.pack_into(">HHHHI", disc, 0xe00, 0xd101, 0x412b, 0x0009, 0x0009, base)

    def record(at, lba, size_, flags, name):
        length = 33 + len(name) + (len(name) % 2 == 0)
        disc[at] = length
        struct.pack_into("<I", disc, at + 2, lba)
        struct.pack_into(">I", disc, at + 6, lba)
        struct.pack_into("<I", disc, at + 10, size_)
        struct.pack_into(">I", disc, at + 14, size_)
        disc[at + 25] = flags
        disc[at + 32] = len(name)
        disc[at + 33:at + 33 + len(name)] = name
        return length

    pvd = 16 * sector
    disc[pvd:pvd + 7] = b"\x01CD001\x01"
    record(pvd + 156, 20, sector, 2, b"\0")
    offset = 20 * sector
    offset += record(offset, 20, sector, 2, b"\0")
    offset += record(offset, 20, sector, 2, b"\1")
    offset += record(offset, 21, len(code), 0, b"BOOT.BIN;1")
    # files whose format is recognized: a sound file stays out of the explorer's ROM space, the text comes in
    aiff = b"FORM" + struct.pack(">I", 1000) + b"AIFFCOMM" + bytes(988)
    offset += record(offset, 23, len(aiff), 0, b"MUSIC.AIF;1")
    disc[23 * sector:23 * sector + len(aiff)] = aiff
    text = b"Abstract of the fixture\r\n"
    offset += record(offset, 24, len(text), 0, b"ABS.TXT;1")
    disc[24 * sector:24 * sector + len(text)] = text
    # two files of no known format; the record of a movie saw the first in the memory of VDP1, the second in work RAM only
    for number, name in enumerate((b"SHAPES.BIN;1", b"STAGE.BIN;1")):
        offset += record(offset, 25 + number, 1024, 0, name)
        disc[(25 + number) * sector:(25 + number) * sector + 1024] = bytes((k * k * 7 + k * 13 + (k >> 3) + number + 1) & 255 for k in range(1024))
    with open(os.path.join(out, "fix_saturn_cd.uses"), "w", encoding="ascii") as uses:
        uses.write("# saturn file uses v1: path\tunpacked\tplain\twork\tsound\tvdp1\tvdp2\tcolor\tvideo\n"
                   "SHAPES.BIN\t1024\t24\t1000\t0\t900\t0\t0\t900\n"
                   "STAGE.BIN\t1024\t0\t1024\t0\t100\t0\t0\t100\n"
                   "STAGE.BIN\t999\t0\t0\t999\t0\t0\t0\t0\n")   # another size: another file
    disc[21 * sector:21 * sector + len(code)] = code
    # sector 22: RTS; NOP and padding, the code the program loads through the CD block
    struct.pack_into(">HHII", disc, 22 * sector, 0x000b, 0x0009, 0x0009000b, 0x0009000b)
    with open(os.path.join(out, "fix_saturn_cd.iso"), "wb") as target:
        target.write(disc)
