#!/usr/bin/env python3
"""deepeel re-reads a *.partial.cov written by a recompiled host.

A small Game Boy fixture is explored through the campaign entry point after a
generated-host report was dropped in its output directory.  The report marks
one instruction as natural code; the campaign must announce it and keep the
byte in the coverage it exports.

Usage: partial_cov_read.py DEEPEEL
"""
import os
import pathlib
import subprocess
import sys
import tempfile

DEEPEEL = pathlib.Path(sys.argv[1]).resolve()
ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
           DEEPEEL_NO_TAS="1", DEEPEEL_NO_WINDOW="1", DEEPEEL_NO_LIVE_MERGE="1")
ENV.pop("M0_COVERAGE", None)
for name in ("DISPLAY", "WAYLAND_DISPLAY"):
    ENV.pop(name, None)

NINTENDO_LOGO = bytes([
    0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B, 0x03, 0x73, 0x00, 0x83,
    0x00, 0x0C, 0x00, 0x0D, 0x00, 0x08, 0x11, 0x1F, 0x88, 0x89, 0x00, 0x0E,
    0xDC, 0xCC, 0x6E, 0xE6, 0xDD, 0xDD, 0xD9, 0x99, 0xBB, 0xBB, 0x67, 0x63,
    0x6E, 0x0E, 0xEC, 0xCC, 0xDD, 0xDC, 0x99, 0x9F, 0xBB, 0xB9, 0x33, 0x3E,
])


def fixture(path):
    rom = bytearray(0x8000)
    rom[0x104:0x134] = NINTENDO_LOGO
    rom[0x134:0x143] = b"PARTIAL COV    "[:16]
    rom[0x143] = 0x00
    rom[0x147] = 0x00
    rom[0x148] = 0x00
    rom[0x149] = 0x00
    rom[0x100:0x104] = bytes([0x00, 0xC3, 0x50, 0x01])
    code = bytes.fromhex("3e01ea00c0fa00c0fe01280406021802060378ea01c018e8")
    rom[0x150:0x150 + len(code)] = code
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def main():
    with tempfile.TemporaryDirectory(prefix="partial_cov_") as tmp:
        root = pathlib.Path(tmp)
        rom = root / "probe.gb"
        fixture(rom)
        out = root / "camp"
        out.mkdir()
        # what m0_partial_cov.h writes: a v1 line followed by its "# rom" index
        (out / "probe.partial.cov").write_text(
            "# deepeel gb coverage v1: bank offset flags hits @address ~context\n"
            "00 0150 21 1 @0150 ~00\n"
            "# rom 150\n")
        cmd = [str(DEEPEEL), str(rom), "--out", str(out), "--time", "1",
               "--no-build", "--no-dasm"]
        done = subprocess.run(cmd, env=ENV, text=True, capture_output=True, timeout=120)
        text = done.stdout + done.stderr
        if done.returncode:
            raise SystemExit(f"campaign failed ({done.returncode}):\n{text[-4000:]}")
        needle = "instructions first seen by generated binaries (*.partial.cov)"
        if needle not in text:
            raise SystemExit(f"deepeel did not read the partial report:\n{text[-4000:]}")
        cov = out / "probe.cov"
        if not cov.is_file():
            raise SystemExit(f"campaign exported no coverage:\n{text[-4000:]}")
        rows = [line.split() for line in cov.read_text().splitlines()
                if line and not line.startswith("#")]
        if not any(int(row[1], 16) == 0x150 and int(row[2], 16) & 1 for row in rows):
            raise SystemExit(f"the reported byte is absent from {cov}:\n{cov.read_text()[:2000]}")
        print("partial cov read: ok (0x150 kept as natural code)")


if __name__ == "__main__":
    main()
