# deepeel desync gb-boot: the real boot ROM's failure path.  The fixture's logo is erased, so the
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
