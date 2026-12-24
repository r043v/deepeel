#!/usr/bin/env python3
"""GBA kernel contract on a generated cartridge: both sides of a branch on the keypad, a call into Thumb, a routine
copied to IWRAM (attributed to its cartridge bytes, both sides of its branch, its words in the code map) and the
interrupt handler reached by a fork. Then the same program as a multiboot image, run from the external RAM."""
import os, subprocess, sys, tempfile

tool, fixtures = sys.argv[1], sys.argv[2]
for name, base, moved in (("fix_gba_branch", 0x08000000, 0), ("fix_gba_multiboot", 0x02000000, 0x20)):
    with tempfile.TemporaryDirectory() as work:
        code = os.path.join(work, "a.code")
        out = subprocess.run([tool, "gba", "explore", os.path.join(fixtures, name + ".gba"), "--jobs", "1", "--code", code,
                              "--text", os.path.join(work, "a.txt"), "--random", "0", "--attract-frames", "0",
                              "--max-steps", "3000", "--max-total", "300000"], check=True, capture_output=True, text=True, cwd=work).stdout
        classes, ram = {}, {}
        for line in open(code):
            f = line.split()
            if line.startswith("#") or len(f) < 4 or not f[1].isdigit() and len(f) == 5: continue
            if len(f) == 5: ram[int(f[0], 16) + base & 0xffffffff] = (f[2], f[3], int(f[4], 16))
            else:
                for at in range(int(f[0], 16), int(f[0], 16) + int(f[1], 16)): classes[at] = (f[2], f[3])
        def expect(offsets, mode, what):
            for at in offsets:
                if at: at += moved
                got = classes.get(at)
                assert got and got[0] in ("natural", "forced", "static") and got[1] == mode, (what, hex(at), got)
        expect((() if moved else (0,)) + (0xc0, 0xc4, 0xd0, 0xd8, 0xe4, 0x100, 0x110, 0x12c), "arm", "ARM path")
        expect((0x160, 0x162), "thumb", "Thumb routine")
        # the return at 0x178 is only behind the forced side: the kernel ends a forced path there without running it
        expect((0x164, 0x16c, 0x170, 0x174), "arm", "routine run in IWRAM")
        expect((0x17c, 0x18c), "arm", "interrupt handler")
        assert ram.get(0x03000000, (0, 0, 0))[1:] == ("arm", 0xe3500000), ram
        assert ram.get(0x03000010, (0, 0, 0))[1:] == ("arm", 0xe2800002), ram
        assert "$4000130" in out and "KEYINPUT" in out, out
print("ok")
