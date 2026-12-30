"""Recognize a shared BSR return above two MOVEM.L slots."""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dsy4

root = Path(sys.argv[2])
rom = root / "fix_desync_m68k.bin"
code = bytearray(128)
# MOVEQ #-8,D1 / ADD.W D1,D5 / BSR.W $50 / ... / MOVEM.L D5/A2,-(A7)
code[0x28:0x30] = bytes.fromhex("72f8 da41 6100 0022")
code[0x50:0x54] = bytes.fromhex("48e7 0420")
rom.write_bytes(code)
paths = []
for value in (8, 24):
    path = root / f"fix_stack_{value}.dsy"
    ram = struct.pack(">III", value, 0, 0x30)
    path.write_bytes(dsy4.header() + dsy4.record(1, [("wram", ram)]))
    paths.append(path)


def compare(*args):
    result = subprocess.run([sys.argv[1], "desync", *paths, "--m68k-rom", rom, *args],
                            capture_output=True, text=True)
    assert result.returncode == 1, result
    return result.stdout


out = compare()
assert "MOVEM.L D5 +0000" in out and "step=-8 (A-B=+2" in out, out
assert "MOVEM.L" not in compare("--ignore", "wram:8-b")
code[0x50] = 0
rom.write_bytes(code)
assert "MOVEM.L" not in compare()
