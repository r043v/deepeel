#!/usr/bin/env python3
"""The DOS native scout (docs/platform/RECOMPILATION-WS-DOS.fr.md, step 4).

A synthetic COM program that installs a keyboard handler (INT 9), loops, and
runs a routine of its own once a key came:
- deepeel explores it;
- a scout is built from a coverage without that routine and the handler, and
  `deepeel scout-run` plays it from power-on with random keys (the DOS
  explorer keeps no snapshot): the removed code comes back as coverage v1;
- rebuilt with what it reported, the scout reports none of it any more.

Usage: dos_scout.py DEEPEEL
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
for name in ("M0_COVERAGE", "DISPLAY", "WAYLAND_DISPLAY"):
    ENV.pop(name, None)

PROGRAM = bytes.fromhex(
    "b80925"        # 100 mov ax,2509h
    "ba1b01"        # 103 mov dx,handler (11Bh)
    "cd21"          # 106 int 21h
    "fb"            # 108 sti
    "ff063001"      # 109 main: inc word [130h]
    "803e320100"    # 10D cmp byte [key],0
    "74f5"          # 112 je main
    "e81100"        # 114 call hidden (128h)
    "ebf0"          # 117 jmp main
    "9090"          # 119
    "50"            # 11B handler: push ax
    "e460"          # 11C in al,60h
    "2ea23201"      # 11E mov cs:[132h],al
    "b020e620"      # 122 mov al,20h; out 20h,al
    "58cf"          # 126 pop ax; iret
    "43"            # 128 hidden: inc bx
    "31c9"          # 129 xor cx,cx
    "41"            # 12B inc cx
    "c3"            # 12C ret
    "90909000000000")
REMOVED = range(0x1b, 0x2d)   # file offsets: the handler and the routine


def run(*args, cwd):
    done = subprocess.run([str(a) for a in args], cwd=cwd, env=ENV, text=True, capture_output=True, timeout=600)
    if done.returncode:
        raise AssertionError(f"{' '.join(map(str, args))}\n{done.stdout[-4000:]}{done.stderr[-4000:]}")
    return done.stdout + done.stderr


def offsets(report):
    return {int(line.split()[2], 16) for line in report.read_text().splitlines() if line.startswith("# rom ")}


def scout(deepeel, root, program, coverage, tag, states):
    run(deepeel, "scout-build", program, coverage, root / f"scout_{tag}", "dos", cwd=root)
    binary = (root / f"scout_{tag}" / "program").read_text()
    snaps, report = root / f"snaps_{tag}", root / f"{tag}.partial.cov"
    snaps.mkdir()
    run(deepeel, "scout-run", binary, states, snaps, root / f"{tag}.screen", report, "4", "7",
        "dos", program, "", cwd=root)
    return binary, report


def main():
    deepeel = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="dos_scout_") as tmp:
        root = Path(tmp)
        program = root / "KEYS.COM"
        program.write_bytes(PROGRAM)
        coverage = root / "cov"
        coverage.mkdir()
        full = root / "full.cov"
        run(deepeel, "dos", "explore", program, "--max-total", "200000", "--cov", full, cwd=root)
        listing = root / "states.txt"
        listing.write_text("")

        lines, keep, gone = full.read_text().splitlines(), True, 0
        part = [lines[0]]
        for line in lines[1:]:
            if not line.startswith("#"):
                keep = int(line.split()[1], 16) not in REMOVED
                gone += not keep
            if keep:
                part.append(line)
        (coverage / "KEYS.cov").write_text("\n".join(part) + "\n")

        _, report = scout(deepeel, root, program, coverage, "first", listing)
        missed = {o for o in offsets(report) if o in REMOVED}
        assert {0x1b, 0x28} <= missed, f"the scout did not run the handler and the routine:\n{report.read_text()[:600]}"
        assert (root / "first.screen").stat().st_size > 320 * 200 * 4, "no picture for the live tile"

        (coverage / "KEYS.partial.cov").write_text(report.read_text())
        _, second = scout(deepeel, root, program, coverage, "second", listing)
        left = (offsets(second) if second.exists() else set()) & missed   # 27h: IRET stays interpreted
        assert not left - {0x27}, f"reported code still interpreted after the rebuild: {sorted(left)[:8]}"
        print(f"dos scout: ok, removed_heads={gone} reported_back={len(missed)}")


if __name__ == "__main__":
    main()
