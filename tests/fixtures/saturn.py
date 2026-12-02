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
