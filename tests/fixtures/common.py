import os
import struct
import sys

# the cartridge header's logo: mandatory data, the boot program refuses the cartridge without it
GB_LOGO = bytes.fromhex("ceed6666cc0d000b03730083000c000d0008111f8889000edccc6ee6ddddd999"
                        "bbbb67636e0eecccdddc999fbbb9333e")

def rom(banks=2, mbc=0x00, ram=0x00, cgb=0x00, title=b"FIXT"):
    r = bytearray(banks * 0x4000)
    r[0x104:0x134] = GB_LOGO
    r[0x134:0x134 + len(title)] = title[:16]
    r[0x143] = cgb
    r[0x147] = mbc
    r[0x148] = {2: 0, 4: 1, 8: 2, 16: 3, 32: 4, 64: 5}.get(banks, 0)
    r[0x149] = ram
    return r

def w(r, addr, *bs):
    r[addr:addr + len(bs)] = bytes(bs)

def save(out, name, r):
    r[0x14D] = (-sum(r[0x134:0x14D]) - 25) & 0xFF   # header checksum, after every write
    path = os.path.join(out, name + ".gb")
    with open(path, "wb") as f:
        f.write(r)
    print("wrote", path, len(r))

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
