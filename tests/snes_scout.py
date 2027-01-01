#!/usr/bin/env python3
"""The SNES native scout (docs/plans/DEEPEEL.fr.md, P6bis).

A synthetic LoROM cartridge whose work is done by its vblank NMI:
- deepeel explores it and keeps snapshots;
- a scout is built from a coverage without the NMI handler, and
  `deepeel scout-run` plays those snapshots: the removed code comes back as
  coverage v1, with states that deepeel loads again;
- rebuilt with what it reported, the scout reports none of it any more;
- from a deepeel snapshot, the scout binary's native code and its --interp
  oracle end on the same fingerprints.

Usage: snes_scout.py DEEPEEL
"""
import re
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ws_scout import offsets, run, scout  # noqa: E402

NMI = 0x8100


def fixture():
    rom = bytearray([0xEA] * 0x8000)
    # SEI; CLC; XCE; LDA #$81; STA $4200; loop: WAI; INC $10; JMP loop
    main = bytes.fromhex("78 18 fb a981 8d0042 cb e610 4c0880")
    rom[:len(main)] = main
    # PHA; LDA $4210; INC $12; LDA $4219; BEQ +2; INC $14; PLA; RTI
    nmi = bytes.fromhex("48 ad1042 e612 ad1942 f002 e614 68 40")
    rom[NMI - 0x8000:NMI - 0x8000 + len(nmi)] = nmi
    rom[0x7FD5] = 0x20
    rom[0x7FD7] = 0x05
    for vector, target in ((0x7FEA, NMI), (0x7FFA, NMI), (0x7FFC, 0x8000)):
        rom[vector:vector + 2] = target.to_bytes(2, "little")
    return rom, range(NMI - 0x8000, NMI - 0x8000 + len(nmi))


def movie(path, frames=240):
    """A synthetic BizHawk movie: the snapshots deepeel keeps while it replays it."""
    names = ("Up", "Down", "Left", "Right", "Select", "Start", "Y", "B", "X", "A", "L", "R")
    lines = ["[Input]", "LogKey:#Reset|Power|#" + "".join(f"P1 {name}|" for name in names)]
    lines += ["|..|" + "".join("X" if (frame >> 4) % 12 == i else "." for i in range(12)) + "|"
              for frame in range(frames)]
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("Header.txt", "Platform SNES\n")
        archive.writestr("Input Log.txt", "\n".join([*lines, "[/Input]"]) + "\n")
    return path


def main():
    deepeel = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="snes_scout_") as tmp:
        root = Path(tmp)
        data, removed = fixture()
        rom = root / "scout.sfc"
        rom.write_bytes(data)
        coverage, kept = root / "scout.deepeel", root / "kept"
        coverage.mkdir()
        kept.mkdir()
        full = root / "full.cov"
        run(deepeel, "snes", "explore", rom, "--tas", movie(root / "pad.bk2"), "--tas-emu", "fixture",
            "--max-total", "3000000", "--snap-dir", kept, "--snap-every", "30",
            "--cov", full, cwd=root)
        states = sorted(kept.glob("*.state"))
        assert states, "deepeel kept no snapshot"
        listing = root / "states.txt"
        listing.write_text("".join(f"{s}\n" for s in states))

        lines, keep, gone = full.read_text().splitlines(), True, 0
        part = [lines[0]]
        for line in lines[1:]:
            if not line.startswith("#"):
                keep = int(line.split()[1], 16) not in removed
                gone += not keep
            if keep:
                part.append(line)
        assert gone, "nothing removed from the coverage"
        (coverage / "scout.cov").write_text("\n".join(part) + "\n")

        program, saved, report = scout(deepeel, root, rom, coverage, "first", listing)
        missed = {o for o in offsets(report) if o in removed}
        assert missed, f"the scout reported none of the removed code:\n{report.read_text()[:600]}"
        assert saved, "no state came back with the new code"
        assert (root / "first.screen").stat().st_size > 256 * 200 * 4, "no picture for the live tile"
        size = states[0].stat().st_size
        assert all(s.stat().st_size == size for s in saved), \
            f"a scout state is not the size of a deepeel snapshot: {[s.stat().st_size for s in saved]} != {size}"
        out = run(deepeel, "snes", "explore", rom, "--from-state", saved[0], "--max-total", "5000",
                  "--cov", root / "again.cov", cwd=root)
        assert "exploring from state" in out, f"deepeel did not load the scout state:\n{out[-2000:]}"

        (coverage / "scout.partial.cov").write_text(report.read_text())
        _, _, second = scout(deepeel, root, rom, coverage, "second", listing)
        left = (offsets(second) if second.exists() else set()) & missed
        assert not left, f"reported code still interpreted after the rebuild: {sorted(left)[:8]}"

        prints = []
        for extra in ((), ("--interp",)):
            out = run(program, "--load-state", states[len(states) // 2], "--frames", "30", *extra, cwd=root)
            prints.append(re.search(r"run_hash=\w+ image_hash=\w+", out).group(0))
        assert prints[0] == prints[1], f"native and interpreter differ from a deepeel snapshot: {prints}"
        print(f"snes scout: ok, snapshots={len(states)} reported_back={len(missed)} "
              f"states_saved={len(saved)} {prints[0]}")


if __name__ == "__main__":
    main()
