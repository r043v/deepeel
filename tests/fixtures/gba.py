import os
import struct

from .common import *  # noqa: F401,F403

def gba_program(base, moved):
    # Hand assembled: offsets are listed on the left, before the move.
    ldr_pc = lambda rd, at, lit: 0xe59f0000 | rd << 12 | (lit - at - 8)
    jump = lambda op, at, to: op | ((to - at - 8) >> 2 & 0xffffff)

    # A pad-dependent branch, a call into Thumb, a routine copied to IWRAM and called there, and an
    # interrupt handler installed for the BIOS.
    words = [jump(0xea000000, 0, 0xc0)] + [0] * 47   # the logo and header area stay empty
    if moved: words += [jump(0xea000000, 0xc0, 0xc0 + moved)] + [0] * (moved // 4 - 1)
    base += moved
    words += [
        ldr_pc(1, 0xc0, 0x140),         # c0 ldr r1, =KEYINPUT
        0xe1d100b0,                     # c4 ldrh r0, [r1]
        0xe3100001,                     # c8 tst r0, #1
        jump(0x0a000000, 0xcc, 0xd8),   # cc beq d8
        0xe2833001,                     # d0 add r3, r3, #1
        jump(0xea000000, 0xd4, 0xdc),   # d4 b dc
        0xe2833002,                     # d8 add r3, r3, #2
        ldr_pc(4, 0xdc, 0x144),         # dc ldr r4, =thumb
        0xe1a0e00f,                     # e0 mov lr, pc
        0xe12fff14,                     # e4 bx r4
        ldr_pc(5, 0xe8, 0x148),         # e8 ldr r5, =copied routine in the cartridge
        ldr_pc(6, 0xec, 0x14c),         # ec ldr r6, =IWRAM
        0xe3a07006,                     # f0 mov r7, #6
        0xe4958004,                     # f4 ldr r8, [r5], #4
        0xe4868004,                     # f8 str r8, [r6], #4
        0xe2577001,                     # fc subs r7, r7, #1
        jump(0x1a000000, 0x100, 0xf4),  # 100 bne f4
        ldr_pc(6, 0x104, 0x14c),        # 104 ldr r6, =IWRAM
        0xe1a0e00f,                     # 108 mov lr, pc
        0xe12fff16,                     # 10c bx r6
        ldr_pc(0, 0x110, 0x150),        # 110 ldr r0, =handler
        ldr_pc(1, 0x114, 0x154),        # 114 ldr r1, =0x03007ffc
        0xe5810000,                     # 118 str r0, [r1]
        ldr_pc(1, 0x11c, 0x158),        # 11c ldr r1, =IE
        0xe3a00001,                     # 120 mov r0, #1
        0xe1c100b0,                     # 124 strh r0, [r1]
        0xe5810008,                     # 128 str r0, [r1, #8]
        0xe2833001,                     # 12c add r3, r3, #1
        jump(0xea000000, 0x130, 0x12c), # 130 b 12c
        0, 0, 0,                        # 134
        0x04000130, base + 0x160 + 1, base + 0x164, 0x03000000, base + 0x17c, 0x03007ffc, 0x04000200, 0,   # 140 literals
        0x47702001,                     # 160 movs r0, #1 ; bx lr
        0xe3500000,                     # 164 cmp r0, #0
        0x0a000001,                     # 168 beq 174
        0xe2800001,                     # 16c add r0, r0, #1
        0xe12fff1e,                     # 170 bx lr
        0xe2800002,                     # 174 add r0, r0, #2
        0xe12fff1e,                     # 178 bx lr
        0xe3a01301,                     # 17c mov r1, #0x04000000
        0xe2811c02,                     # 180 add r1, r1, #0x200
        0xe3a00001,                     # 184 mov r0, #1
        0xe1c100b2,                     # 188 strh r0, [r1, #2]
        0xe12fff1e,                     # 18c bx lr
    ]
    return struct.pack("<%dI" % len(words), *words).ljust(0x400, b"\0")

def build_gba(out):
    # fix_gba_branch: the cartridge; fix_gba_multiboot: the same program linked for the external RAM, behind the entry
    # branch and the two bytes the link cable transfer fills in.
    for name, base, moved in (("fix_gba_branch", 0x08000000, 0), ("fix_gba_multiboot", 0x02000000, 0x20)):
        with open(os.path.join(out, name + ".gba"), "wb") as f:
            f.write(gba_program(base, moved))
    # Reset in ARM, enter Thumb at 8, then branch to the cartridge in ARM.
    with open(os.path.join(out, "fix_gba_bios.bin"), "wb") as f:
        f.write(struct.pack("<IIHHH", 0xe3a00009, 0xe12fff10, 0x2108, 0x0609, 0x4708).ljust(0x4000, b"\0"))
    # Alternate ARM and Thumb in EWRAM. Replace ADD #1 with ADD #2 after 65536 iterations.
    image = bytearray(gba_program(0x02000000, 0x20))
    struct.pack_into("<10I", image, 0xe0,
                     0xe59f4028, 0xe59f5028, 0xe59f6028, 0xe2833001,
                     0xeb000003, 0xe3530801, 0x05856000, 0x1afffffa, 0xeafffff9, 0xe12fff14)
    struct.pack_into("<3I", image, 0x110, 0x02000121, 0x020000ec, 0xe2833002)
    # ARM BL calls the BX stub. Thumb BEQ targets the next halfword on alternate
    # laps (Z is set while the counter is even). The ARM return address survives a Thumb BL.
    struct.pack_into("<11H", image, 0x120, 0x4618, 0x07c0, 0x0840, 0xd0ff, 0x4671,
                     0xf000, 0xf802, 0x4708, 0x0000, 0x3701, 0x4770)
    with open(os.path.join(out, "fix_gba_native.gba"), "wb") as f:
        f.write(image)
