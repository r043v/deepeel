#!/usr/bin/env python3
"""The SRAM of a recompiled GBA cartridge outlives its process: a first run
writes a pattern and leaves a save file, a second one, given that file alone
(no machine state), reads it back. Faithful and port builds keep a save file
each and must write the same one; a blank save must fail the read-back check.

usage: gba_sram.py M0RECOMP FIXTURE_DIR
"""
from pathlib import Path
import subprocess
import sys
import tempfile

PATTERN = bytes((i * 37 + 11) & 255 for i in range(256))
LAST = 0x5A
SAVE = PATTERN + b"\xff" * (0x8000 - 257) + bytes([LAST])


def run(*command):
    result = subprocess.run([str(item) for item in command], capture_output=True, text=True)
    if result.returncode:
        sys.exit(f"{command}\n{result.stdout}\n{result.stderr}")
    return result.stdout


def read_back(iwram):
    """The cartridge copies what it finds in SRAM to the start of IWRAM."""
    return iwram.read_bytes()[:257] == PATTERN + bytes([LAST])


def main():
    recompiler, rom = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve() / "fix_gba_sram.gba"
    with tempfile.TemporaryDirectory(prefix="gba-sram-") as name:
        work = Path(name)

        def build(kind, *options):
            out = work / kind
            run(recompiler, rom, "--target", "desktop", "-o", out, *options)
            run("cmake", "-S", out, "-B", out / "build", "-DM0_GBA_WINDOW=OFF")
            run("cmake", "--build", out / "build", "--parallel", "1")
            return out / "build/m0_gba"

        def launch(program, save, *options):
            dump = work / "iwram.bin"
            dump.unlink(missing_ok=True)
            out = run(program, rom, "--frames", "2", "--save", save, "--dump", dump, *options)
            return out, dump

        # The map takes both paths: the blank cartridge and the written one.
        interpreted = build("interpreted")
        maps = []
        for index in range(2):
            maps += ["--coverage", work / f"{index}.code"]
            launch(interpreted, work / "map.sav", "--code", maps[-1])

        saves = []
        for kind, options in (("faithful", ()), ("port", ("--gba-port",))):
            program = build(kind, *maps, *options)
            assert (work / kind / "gba_port.cmake").exists() == (kind == "port"), kind
            save = work / f"{kind}.sav"
            out, dump = launch(program, save)
            assert "interpreted=0 " in out, (kind, out)
            assert not read_back(dump), (kind, "the pattern was there before any run")
            assert save.read_bytes() == SAVE, (kind, "save file")
            written = save.stat().st_mtime_ns

            out, dump = launch(program, save)   # a new process, the save file alone
            assert "interpreted=0 " in out, (kind, out)
            assert read_back(dump), (kind, "the pattern was not read back")
            assert save.read_bytes() == SAVE and save.stat().st_mtime_ns == written, (kind, "save rewritten")

            blank = work / f"{kind}-blank.sav"  # the check must be able to fail
            blank.write_bytes(b"")
            assert not read_back(launch(program, blank)[1]), (kind, "a blank save passes the check")
            saves.append(save.read_bytes())
        assert saves[0] == saves[1]
    print("SRAM pattern read back by a new process, faithful and port saves identical")


main()
