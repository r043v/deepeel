#!/usr/bin/env python3
"""Game Boy banks and mutable code: the same PC in three MBC1 banks, JP HL, and routines rewritten in WRAM and HRAM.

Synthetic cartridge.  Every call leaves its own byte in WRAM; the precise project, the port and the interpreter must
agree, so no stale translation can run."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cov_loop import gb_fixture  # noqa: E402
from gb_cgb_ports import run  # noqa: E402


def cartridge(path: Path) -> None:
    gb_fixture(path)                                        # the header and entry deepeel and the hosts accept
    rom = bytearray(path.read_bytes()).ljust(0x10000, b"\x00")
    code = bytearray.fromhex("31f0df 1100c0")               # LD SP; LD DE,$C000 (where the answers go)
    trampoline = 0x3F00
    rom[trampoline] = 0xE9                                  # JP HL
    for bank in (1, 2, 3, 1):
        code += bytes([0x3E, bank, 0xEA, 0x00, 0x20, 0xCD, 0x00, 0x40])
        code += bytes([0x21, 0x00, 0x40, 0xCD, trampoline & 0xFF, trampoline >> 8])
    for base in (0xC100, 0xFF80):                           # LD A,n; LD (DE),A; INC DE; RET, rewritten twice
        for i, byte in enumerate((0x3E, 0x00, 0x12, 0x13, 0xC9)):
            code += bytes([0x3E, byte, 0xEA, (base + i) & 0xFF, (base + i) >> 8])
        for value in (0x11, 0x22, 0x33):
            code += bytes([0x3E, value, 0xEA, (base + 1) & 0xFF, (base + 1) >> 8, 0xCD, base & 0xFF, base >> 8])
    code += bytes([0x18, 0xFE])
    rom[0x150:0x150 + len(code)] = code
    for bank in (1, 2, 3):                                  # the same PC, one signature a bank
        rom[bank * 0x4000:bank * 0x4000 + 5] = bytes([0x3E, 0xB0 + bank, 0x12, 0x13, 0xC9])
    rom[0x147], rom[0x148] = 0x01, 0x01                     # MBC1, 64 KiB
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def main():
    deepeel, cli, work = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    work.mkdir(parents=True, exist_ok=True)
    rom = work / "banks.gb"
    cartridge(rom)
    coverage = work / "banks.cov"
    coverage.unlink(missing_ok=True)
    run(deepeel, "explore", rom, "--attract-frames", "0", "--max-total", "20000", "--max-steps", "1000",
        "--cov", coverage)
    states = {}
    for tag, options in (("precise", ["--meta-precise"]), ("port", ["--port"])):
        out = work / tag
        run(cli, "--system", "gameboy", rom, "--target", "pc", "--output-prefix", tag, "-o", out,
            "--coverage", coverage, *options)
        source = out / "host" if (out / "host" / "CMakeLists.txt").is_file() else out
        run("cmake", "-S", source, "-B", work / (tag + "-build"), "-DCMAKE_BUILD_TYPE=Release")
        run("cmake", "--build", work / (tag + "-build"))
        host = work / (tag + "-build") / (tag + "_host")
        for mode, extra in ((tag, []), (tag + " --interp", ["--interp"])):
            lines = run(host, "--frames", "4", *extra).splitlines()
            states[mode] = next(l for l in lines if l.startswith("wram_hash "))
            print(f"{mode:18} {states[mode]}  {lines[0]}")
    # the executed RAM code and the covered misses, fed back: only the two entry instructions stay interpreted
    archive, miss = work / "ram.txt", work / "miss.cov"
    run(deepeel, "explore", rom, "--attract-frames", "0", "--max-total", "20000", "--max-steps", "1000",
        "--cov", work / "again.cov", "--rtcode", archive)
    run(work / "port-build" / "port_profile", "--frames", "4", "--coverage", miss)
    out = work / "fed"
    run(cli, "--system", "gameboy", rom, "--target", "pc", "--output-prefix", "fed", "-o", out,
        "--coverage", coverage, "--coverage", miss, "--rtcode", archive, "--port")
    run("cmake", "-S", out / "host", "-B", work / "fed-build", "-DCMAKE_BUILD_TYPE=Release")
    run("cmake", "--build", work / "fed-build")
    lines = run(work / "fed-build" / "fed_host", "--frames", "4").splitlines()
    print(f"{'port, fed back':18} {lines[0]}")
    assert next(l for l in lines if l.startswith("wram_hash ")) == states["port"], "the fed project disagrees"
    assert int(lines[0].split()[-1]) <= 2, "executed code is still interpreted after feeding it back"
    assert len(set(states.values())) == 1, "the modes disagree"
    print("gb banks and ram code ok")


if __name__ == "__main__":
    main()
