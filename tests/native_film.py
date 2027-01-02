#!/usr/bin/env python3
"""A movie replayed by the recompiled game: the build knows only the code run without
input, the movie presses A, and the code behind that press comes back as coverage v1.

Usage: native_film.py DEEPEEL [nes] [gb]
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import zipfile

# the m0boy tests own the Game Boy header: the HLE boot program refuses a cartridge without its logo
sys.path.insert(0, str(pathlib.Path(os.environ.get("M0BOY_DIR") or
                                    pathlib.Path(__file__).resolve().parents[2] / "m0boy") / "tests"))
from gb_port_fixture import NINTENDO_LOGO  # noqa: E402

DEEPEEL = str(pathlib.Path(sys.argv[1]).resolve())
ENV = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
ENV.pop("M0_COVERAGE", None)
FRAMES, PRESS = 120, 40


def nes(path):
    """Poll the pad until A, then jump through a pointer to $9000 (no static target)."""
    prg = bytearray([0xEA] * 0x8000)
    prg[0:28] = bytes.fromhex("a901 8d1640 a900 8d1640 ad1640 2901 f0ef a900 8500 a990 8501 6c0000".replace(" ", ""))
    prg[0x1000:0x1007] = bytes.fromhex("a942 8500 4c0490".replace(" ", ""))
    for vector in (0x7FFA, 0x7FFC, 0x7FFE):
        prg[vector:vector + 2] = bytes([0x00, 0x80])
    path.write_bytes(b"NES\x1a" + bytes([2, 1, 1, 0]) + bytes(8) + bytes(prg) + bytes(8192))
    movie = path.with_suffix(".fm2")
    movie.write_text("version 3\n" + "".join(
        "|0|" + (".......A" if frame >= PRESS else "........") + "|........||\n" for frame in range(FRAMES)))
    return movie, 0x1000


def gb(path):
    """Poll the pad until A, then JP HL to $0400."""
    rom = bytearray(0x8000)
    rom[0x100:0x104] = bytes.fromhex("00c35001")
    rom[0x104:0x134] = NINTENDO_LOGO
    rom[0x150:0x15E] = bytes.fromhex("3e10 e000 f000 cb47 20f6 210004 e9".replace(" ", ""))
    rom[0x400:0x406] = bytes.fromhex("3e42 e080 18fe".replace(" ", ""))
    checksum = 0
    for value in rom[0x134:0x14D]:
        checksum = (checksum - value - 1) & 0xFF
    rom[0x14D] = checksum
    path.write_bytes(rom)
    movie = path.with_suffix(".bk2")
    names = ("Up", "Down", "Left", "Right", "Start", "Select", "B", "A", "Power")
    lines = ["[Input]", "LogKey:#" + "".join(name + "|" for name in names)]
    lines += ["|" + (".......A." if frame >= PRESS else ".........") + "|" for frame in range(FRAMES)]
    with zipfile.ZipFile(movie, "w") as archive:
        archive.writestr("Header.txt", "Platform GB\n")
        archive.writestr("Input Log.txt", "\n".join([*lines, "[/Input]"]) + "\n")
    return movie, 0x400


def run(*args, cwd):
    done = subprocess.run([str(a) for a in args], cwd=cwd, env=ENV, text=True, capture_output=True, timeout=600)
    if done.returncode:
        raise AssertionError(f"{args[1:3]} failed:\n{done.stdout[-4000:]}{done.stderr[-4000:]}")
    return done.stdout + done.stderr


def offsets(report):
    return {int(line.split()[2], 16) for line in report.read_text().splitlines() if line.startswith("# rom ")}


def check(platform, root):
    rom = root / ("film.nes" if platform == "nes" else "film.gb")
    movie, target = {"nes": nes, "gb": gb}[platform](rom)
    coverage = root / "film.deepeel"
    coverage.mkdir()
    # no movie, no fork: only the path without input is known to the build
    cli = ["nes", "explore"] if platform == "nes" else ["explore"]
    run(DEEPEEL, *cli, rom, "--observe", "--jobs", "1", "--max-total", "200000", "--cov", coverage / "film.cov",
        cwd=root)
    run(DEEPEEL, "scout-build", rom, coverage, root / "scout", cwd=root)
    program = (root / "scout" / "program").read_text()
    snaps, report = root / "snaps", root / "native.partial.cov"
    snaps.mkdir()
    run(DEEPEEL, "scout-run", program, "-", snaps, root / "screen.frame", report, "60", "1", platform, rom, "",
        movie, "fixture", cwd=root)
    found = offsets(report) if report.exists() else set()
    assert target in found, f"{platform}: the code behind A was not reported: {sorted(map(hex, found))}"
    assert 0x150 not in found and (platform != "nes" or 0 not in found), f"{platform}: known code interpreted again"
    print(f"{platform}: {len(found)} new instruction(s) reported by the native replay")


if __name__ == "__main__":   # campaign_timelines.py takes the cartridge and its movie from here
    for name in sys.argv[2:] or ["nes", "gb"]:
        with tempfile.TemporaryDirectory(prefix="native_film_") as tmp:
            check(name, pathlib.Path(tmp))
