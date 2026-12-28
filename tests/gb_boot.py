# deepeel desync gb-boot: the real boot ROM's failure path, then the boot ROM HLE against the real
# DMG and CGB boot ROMs on synthetic cartridges (registers, clock, memories, I/O and the whole state
# at the cartridge's first instruction).  Failure path:  The fixture's logo is erased, so the
# boot ROM never hands the machine over: both sides must report the same lock, and the locked states
# recorded at the frame budget must be identical.
# The reference needs a boot ROM image, which never enters the repository: the test skips without one.
import glob
import pathlib
import subprocess
import sys
import tempfile

exe, fixture, firmware = sys.argv[1:]
images = glob.glob(str(pathlib.Path(firmware) / "gb" / "*Boot ROM*"))
if not images:
    print("skipped: no Game Boy boot ROM image in the firmware directory")
    sys.exit(77)

with tempfile.TemporaryDirectory() as d:
    out = str(pathlib.Path(d) / "boot")
    rom = bytearray(pathlib.Path(fixture).read_bytes())
    rom[0x104:0x134] = bytes(0x30)
    fixture = str(pathlib.Path(d) / "no_logo.gb")
    pathlib.Path(fixture).write_bytes(rom)
    r = subprocess.run([exe, "desync", "gb-boot", fixture, "--bios", images[0], "--bios-b", images[0],
                        "--max-frames", "400", "--out", out], capture_output=True, text=True, timeout=120)
    assert r.returncode == 0, r.stdout + r.stderr
    lines = r.stdout.splitlines()
    locked = [x for x in lines if " locked: " in x]
    assert len(locked) == 2, r.stdout
    assert "identical over" in r.stdout, r.stdout
    assert len(list(pathlib.Path(d).glob("boot/*.dsy"))) == 2, r.stdout
    print(r.stdout.strip())


def cartridge(cgb_flag, title, licensee):
    r = bytearray(0x8000)
    r[0x100:0x104] = bytes([0x00, 0xC3, 0x50, 0x01])
    r[0x150:0x152] = bytes([0x18, 0xFE])
    # the header logo the boot ROM checks (mandatory cartridge data)
    r[0x104:0x134] = bytes.fromhex("ceed6666cc0d000b03730083000c000d0008111f8889000e"
                                   "dccc6ee6ddddd999bbbb67636e0eecccdddc999fbbb9333e")
    r[0x134:0x134 + len(title)] = title
    r[0x143] = cgb_flag
    r[0x14B] = licensee
    s = 0
    for a in range(0x134, 0x14D):
        s = (s - r[a] - 1) & 0xFF
    r[0x14D] = s
    return bytes(r)


# the HLE's state is the real boot ROM's (the CGB run takes the console's colour program, whatever the cartridge)
for kind, variant, carts in (
        ("gb", "dmg1", [(0x00, b"SYNTH", 0)]),
        ("cgb", "cgb1", [(0x80, b"SYNTH", 0x33), (0xC0, b"SYNTH", 0x33), (0x00, b"SYNTH", 0), (0x00, b"ZELDA", 1)])):
    boot = glob.glob(str(pathlib.Path(firmware) / kind / "*Boot ROM*(Rev 1)*"))
    if not boot:
        print(f"no {kind} boot ROM image: the {variant} comparison is not run")
        continue
    with tempfile.TemporaryDirectory() as d:
        for n, (flag, title, licensee) in enumerate(carts):
            path = pathlib.Path(d) / f"syn{n}.gb"
            path.write_bytes(cartridge(flag, title, licensee))
            r = subprocess.run([exe, "desync", "gb-boot", str(path), "--bios", boot[0], "--hle", variant,
                                "--out", str(pathlib.Path(d) / f"out{n}")], capture_output=True, text=True, timeout=300)
            assert r.returncode == 0 and "identical over" in r.stdout, f"{variant} {flag:#x}: " + r.stdout + r.stderr
        print(f"{variant}: {len(carts)} synthetic cartridges identical to the boot ROM")
