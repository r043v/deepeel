#!/usr/bin/env python3
"""CGB registers read at a constant address by a true port: VBK, SVBK, KEY1 and HDMA5.

Synthetic CGB cartridge, read by LDH A,(a8) and LDH A,(C) under two bank settings; the answers stay in WRAM.  The
precise project, the port and the interpreter must agree."""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cov_loop import gb_fixture  # noqa: E402


def run(*args, **env):
    r = subprocess.run([str(a) for a in args], text=True, capture_output=True,
                       env=dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy", **env))
    if r.returncode:
        raise SystemExit(" ".join(map(str, args)) + "\n" + r.stdout + r.stderr)
    return r.stdout


def cartridge(path: Path) -> None:
    gb_fixture(path)                                        # the header and entry deepeel and the hosts accept
    rom = bytearray(path.read_bytes())
    code = bytearray()
    at = 0xC000
    for vbk, svbk in ((0, 2), (1, 3)):
        code += bytes([0x3E, vbk, 0xE0, 0x4F, 0x3E, svbk, 0xE0, 0x70])
        for register in (0x4F, 0x70, 0x4D, 0x55):
            for read in (bytes([0xF0, register]), bytes([0x0E, register, 0xF2])):
                code += read + bytes([0xEA, at & 0xFF, at >> 8])
                at += 1
    code += bytes([0x18, 0xFE])
    rom[0x150:0x150 + len(code)] = code
    rom[0x143] = 0xC0
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def main():
    deepeel, cli, work = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    work.mkdir(parents=True, exist_ok=True)
    rom = work / "ports.gbc"
    cartridge(rom)
    coverage = work / "ports.cov"
    coverage.unlink(missing_ok=True)

    def build(tag, *options):
        out = work / tag
        run(cli, "--system", "gameboy", rom, "--cgb", "--target", "pc", "--output-prefix", tag, "-o", out, *options)
        source = out / "host" if (out / "host" / "CMakeLists.txt").is_file() else out
        run("cmake", "-S", source, "-B", work / (tag + "-build"), "-DCMAKE_BUILD_TYPE=Release")
        run("cmake", "--build", work / (tag + "-build"))
        return work / (tag + "-build") / (tag + "_host"), out

    run(deepeel, "explore", rom, "--attract-frames", "0", "--max-total", "20000", "--max-steps", "1000",
        "--cov", coverage)
    states = {}
    for tag, options in (("precise", ["--meta-precise"]), ("port", ["--port"])):
        host, out = build(tag, "--coverage", coverage, *options)
        for mode, extra in ((tag, []), (tag + " --interp", ["--interp"])):
            states[mode] = next(l for l in run(host, "--frames", "4", *extra).splitlines() if l.startswith("wram_hash "))
        if tag == "port":
            code = "".join(f.read_text() for f in out.rglob("*.c") if "gen" in f.name)
            assert "gbl_gen_port_rd_const_port(0x4f)" in code.lower(), "the constant read was not taken"
    for mode, state in states.items():
        print(f"{mode:18} {state}")
    assert len(set(states.values())) == 1, "the three modes disagree"
    print("gb cgb ports ok")


if __name__ == "__main__":
    main()
