#!/usr/bin/env python3
"""The last UxROM bank seen through both windows ($8000 and $C000) survives every step of the coverage loop.

Synthetic cartridge.  The fixed window calls the routine at $8100 with banks 0, 1 and 3 selected, then the same
bank 3 bytes at $C100.  Both producers (deepeel, the m0boy host) must name both views, and the project built from
deepeel's coverage must interpret neither."""
from __future__ import annotations

import argparse
import os
import subprocess
from pathlib import Path


def cartridge() -> bytes:
    prg = bytearray([0xEA] * 0x10000)
    for bank in range(4):                                   # LDA #$A0+bank; STA $10,X; INX; RTS
        at = bank * 0x4000 + 0x100
        prg[at:at + 6] = bytes([0xA9, 0xA0 + bank, 0x95, 0x10, 0xE8, 0x60])
    code = bytearray([0x78, 0xD8, 0xA2, 0x00])
    for bank in (0, 1, 3):
        code += bytes([0xA9, bank, 0x8D, 0x00, 0x80, 0x20, 0x00, 0x81])
    code += bytes([0x20, 0x00, 0xC1])
    at = 0xC000 + len(code)
    code += bytes([0x4C, at & 0xFF, at >> 8])
    prg[0xC000:0xC000 + len(code)] = code
    prg[0xC080] = 0x40                                      # RTI
    for vector, target in ((0xFFFA, 0xC080), (0xFFFC, 0xC000), (0xFFFE, 0xC080)):
        prg[vector:vector + 2] = target.to_bytes(2, "little")
    return b"NES\x1a" + bytes([4, 0, 0x20, 0x00]) + bytes(8) + bytes(prg)


def run(*args, **env):
    r = subprocess.run([str(a) for a in args], text=True, capture_output=True,
                       env=dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy", **env))
    if r.returncode:
        raise SystemExit(" ".join(map(str, args)) + "\n" + r.stdout + r.stderr)
    return r.stdout


def views(cov: Path) -> set[int]:
    """CPU addresses the coverage gives for the first byte of bank 3's routine."""
    found: set[int] = set()
    for line in cov.read_text().splitlines():
        fields = line.split()
        if fields[:1] == ["03"] and int(fields[1], 16) & 0x3FFF == 0x100:   # the two writers spell the offset apart
            found |= {int(token[1:], 16) for token in fields if token.startswith("@")}
    return found


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--deepeel", required=True)
    ap.add_argument("--recompiler", required=True)
    ap.add_argument("--work", required=True, type=Path)
    a = ap.parse_args()
    a.work.mkdir(parents=True, exist_ok=True)
    rom, cov = a.work / "views.nes", a.work / "views.cov"
    rom.write_bytes(cartridge())
    run(a.deepeel, "nes", "explore", rom, "--attract-frames", "0", "--max-total", "20000", "--max-steps", "1000",
        "--cov", cov)
    assert views(cov) == {0x8100, 0xC100}, f"deepeel names {views(cov)}"
    project = a.work / "project"
    run(a.recompiler, "--system", "nes", rom, "--target", "desktop", "--output-prefix", "views", "-o", project,
        "--meta-precise", "--coverage", cov)
    run("cmake", "-S", project / "host", "-B", a.work / "build", "-DCMAKE_BUILD_TYPE=Release")
    run("cmake", "--build", a.work / "build")
    host = a.work / "build" / "views_host"
    missed, played = a.work / "missed.cov", a.work / "played.cov"
    missed.unlink(missing_ok=True)
    played.unlink(missing_ok=True)
    native = run(host, "--frames", "4", M0_COVERAGE=str(missed))
    reference = run(host, "--frames", "4", "--coverage", played)      # interprets everything
    assert native == reference, f"native {native} != interpreter {reference}"
    assert views(played) == {0x8100, 0xC100}, f"the host names {views(played)}"
    left = views(missed) if missed.is_file() else set()
    assert not left, f"still interpreted at {sorted(map(hex, left))}"
    print("nes views ok")


if __name__ == "__main__":
    main()
