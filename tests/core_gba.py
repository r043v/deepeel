#!/usr/bin/env python3
"""GBA kernel contract on a generated cartridge: both sides of a branch on the keypad, a call into Thumb, a routine
copied to IWRAM (attributed to its cartridge bytes, both sides of its branch, its words in the code map) and the
interrupt handler reached by a fork. Then the same program as a multiboot image, run from the external RAM.
A snapshot restarts in another process, and the instructions met in RAM go from one run to the next."""
import os, subprocess, sys, tempfile, zipfile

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

        # a snapshot carries its memory: a process with a page store of its own finds the routine in IWRAM
        def explore(where, *options):
            os.mkdir(os.path.join(work, where))
            profile = os.path.join(work, where, "met.ram")
            if where == "read": os.rename(os.path.join(work, "movie", "met.ram"), profile)
            subprocess.run([tool, "gba", "explore", os.path.join(fixtures, name + ".gba"), "--jobs", "1", "--state-dir", os.path.join(work, where, "state"),
                            "--random", "0", "--observe", "--no-closure", "--ram-profile", profile, *options], check=True, capture_output=True, cwd=work)
            lines = open(profile).read().splitlines()
            assert lines[0] == "deepeel-gba-ram-v1", lines
            return {int(l.split()[0], 16) + base & 0xffffffff: l.split()[2:] for l in lines[1:]}
        movie, snaps = os.path.join(work, "idle.bk2"), os.path.join(work, "snaps")
        os.mkdir(snaps)
        with zipfile.ZipFile(movie, "w") as z:
            z.writestr("Header.txt", "MovieVersion BizHawk v2.0.0\nPlatform GBA\n")
            z.writestr("Input Log.txt", "[Input]\nLogKey:#Up|Down|Left|Right|Start|Select|B|A|L|R|Power|\n" + "|...........|\n" * 24 + "[/Input]\n")
        met = explore("movie", "--tas", movie, "--tas-emu", "BizHawk 2.8", "--no-sessions", "--no-start-attract", "--snap-every", "10", "--snap-dir", snaps, "--random-patience", "1")
        iwram = {at: line for at, line in met.items() if at >> 24 == 3}
        assert iwram and all(line[0] == "natural" for line in iwram.values()), met
        state = os.path.join(snaps, "s10.state")
        again = os.path.join(work, "again.state")
        subprocess.run([tool, "gba", "explore", os.path.join(fixtures, name + ".gba"), "--jobs", "1", "--state-dir", os.path.join(work, "other"),
                        "--from-state", state, "--resave", again], check=True, capture_output=True, cwd=work)
        code = b"".join(int(iwram[at][2], 16).to_bytes(4, "little") for at in sorted(iwram))
        one, two = open(state, "rb").read(), open(again, "rb").read()
        assert code in one and code in two and len(one) == len(two) and one[-1024:] == two[-1024:], (len(one), len(two))
        with open(state, "r+b") as f: f.truncate(os.path.getsize(state) - 1)
        assert subprocess.run([tool, "gba", "explore", os.path.join(fixtures, name + ".gba"), "--jobs", "1", "--from-state", state],
                              capture_output=True, cwd=work).returncode, "a state cut short was accepted"
        # Multiple natural encodings survive save/reload. Ignore duplicates
        # and forced guesses at a site with known natural instructions.
        offset = (0x03007e00 - base) & 0xffffffff
        with open(os.path.join(work, "movie", "met.ram"), "a") as profile:
            for kind, word in (("forced", 1), ("natural", 2), ("natural", 3), ("natural", 2), ("forced", 4)):
                profile.write(f"{offset:x} 4 {kind} arm e3a000{word:02x}\n")
        kept = explore("read", "--no-start-attract", "--attract-frames", "0", "--max-total", "1")
        assert iwram.items() <= kept.items(), kept
        with open(os.path.join(work, "read", "met.ram")) as profile:
            versions = sorted(line.split()[2:] for line in profile if line.startswith(f"{offset:x} "))
        assert versions == [["natural", "arm", "e3a00002"], ["natural", "arm", "e3a00003"]], versions

# A real BIOS is separate from the cartridge. Only executed words belong in
# the AOT map, with addresses relative to the cartridge, never in the RAM profile.
with tempfile.TemporaryDirectory() as work:
    code = os.path.join(work, "bios.code")
    ram = os.path.join(work, "ram.code")
    subprocess.run([tool, "gba", "explore", os.path.join(fixtures, "fix_gba_branch.gba"),
                    "--bios", os.path.join(fixtures, "fix_gba_bios.bin"), "--code", code,
                    "--ram-profile", ram, "--random", "0", "--attract-frames", "0",
                    "--max-total", "1000", "--jobs", "1"], check=True, stdout=subprocess.DEVNULL)
    with open(code) as f:
        lines = f.read().splitlines()
    assert lines[2].startswith("image 1024 "), lines[:3]
    words = [line for line in lines if line.startswith("f800")]
    assert words == ["f8000000 4 natural arm e3a00009", "f8000004 4 natural arm e12fff10",
                     "f8000008 2 natural thumb 2108", "f800000a 2 natural thumb 609",
                     "f800000c 2 natural thumb 4708"], words
    with open(ram) as f:
        assert not any(line.startswith("f800") for line in f)
print("ok")
