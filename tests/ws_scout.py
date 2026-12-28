#!/usr/bin/env python3
"""The WonderSwan native scout (docs/platform/RECOMPILATION-WS-DOS.fr.md, step 1bis).

A synthetic cartridge, mono and color:
- deepeel explores it and keeps snapshots;
- a scout is built from a coverage with part of the program removed, and
  `deepeel scout-run` plays those snapshots: the removed code comes back as
  coverage v1, with states that deepeel loads again;
- rebuilt with what it reported, the scout reports none of it any more;
- from a deepeel snapshot, the scout binary's native code and its --interp
  oracle end on the same fingerprints.

Usage: ws_scout.py DEEPEEL
"""
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

M0BOY = Path(os.environ.get("M0BOY_DIR") or Path(__file__).resolve().parents[2] / "m0boy")
sys.path.insert(0, str(M0BOY / "tests"))
from ws_fixture import fixture  # noqa: E402

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
for name in ("M0_COVERAGE", "DISPLAY", "WAYLAND_DISPLAY"):
    ENV.pop(name, None)


def run(*args, cwd):
    done = subprocess.run([str(a) for a in args], cwd=cwd, env=ENV, text=True, capture_output=True, timeout=600)
    if done.returncode:
        raise AssertionError(f"{' '.join(map(str, args))}\n{done.stdout[-4000:]}{done.stderr[-4000:]}")
    return done.stdout + done.stderr


def movie(path, frames=240):
    """A synthetic BizHawk movie: the snapshots deepeel keeps while it replays it."""
    names = ("Y1", "Y3", "X1", "X3", "A", "B", "Start")
    lines = ["[Input]", "LogKey:#" + "".join(name + "|" for name in names)]
    lines += ["|" + "".join(name[0] if (frame >> 4) % 8 == i else "." for i, name in enumerate(names)) + "|"
              for frame in range(frames)]
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("Header.txt", "Platform WSWAN\n")
        archive.writestr("Input Log.txt", "\n".join([*lines, "[/Input]"]) + "\n")
    return path


def offsets(report):
    return {int(line.split()[2], 16) for line in report.read_text().splitlines() if line.startswith("# rom ")}


def scout(deepeel, root, rom, coverage, tag, states):
    run(deepeel, "scout-build", rom, coverage, root / f"scout_{tag}", cwd=root)
    program = (root / f"scout_{tag}" / "program").read_text()
    snaps, report = root / f"snaps_{tag}", root / f"{tag}.partial.cov"
    snaps.mkdir()
    run(deepeel, "scout-run", program, states, snaps, root / f"{tag}.screen", report, "4", "7", cwd=root)
    return program, sorted(snaps.glob("*.state")), report


def check(deepeel, root, color):
    rom = root / ("scout.wsc" if color else "scout.ws")
    data, _, labels = fixture(color=color, av=True)
    if color:   # with 8 KiB of save RAM, which a snapshot does not carry
        data = bytearray(data)
        data[-5] = 1
    rom.write_bytes(data)
    coverage, kept = root / "scout.deepeel", root / "kept"
    coverage.mkdir()
    kept.mkdir()
    full = root / "full.cov"
    run(deepeel, "ws", "explore", rom, "--tas", movie(root / "pad.bk2"), "--tas-emu", "fixture", "--max-total", "3000000", "--snap-dir", kept,
        "--snap-every", "30", "--cov", full, cwd=root)
    states = sorted(kept.glob("*.state"))
    assert states, "deepeel kept no snapshot"
    listing = root / "states.txt"
    listing.write_text("".join(f"{s}\n" for s in states))
    size = states[0].stat().st_size

    # the coverage without the frame interrupt handlers: the scout has to interpret them
    removed = range(labels["irq_ip"], 0x2600)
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
    assert all(s.stat().st_size == size for s in saved), "a scout state is not the size of a deepeel snapshot"
    assert (root / "first.screen").stat().st_size > 224 * 144 * 4, "no picture for the live tile"
    run(deepeel, "ws", "explore", rom, "--from-state", saved[0], "--max-total", "5000", "--cov", root / "again.cov",
        cwd=root)

    # what it reported, fed back to the next build
    (coverage / "scout.partial.cov").write_text(report.read_text())
    _, _, second = scout(deepeel, root, rom, coverage, "second", listing)
    left = (offsets(second) if second.exists() else set()) & missed
    assert not left, f"reported code still interpreted after the rebuild: {sorted(left)[:8]}"

    # from a snapshot of the instrumented machine, native and interpreter agree
    prints = []
    for extra in ((), ("--interp",)):
        out = run(program, "--load-state", states[len(states) // 2], "--frames", "30", *extra, cwd=root)
        prints.append(re.search(r"run_hash=\w+ state_hash=\w+", out).group(0))
    assert prints[0] == prints[1], f"native and interpreter differ from a deepeel snapshot: {prints}"
    print(f"{'color' if color else 'mono'}: snapshots={len(states)} removed_heads={gone} "
          f"reported_back={len(missed)} states_saved={len(saved)} {prints[0]}")


def main():
    deepeel = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="ws_scout_") as tmp:
        for color in (False, True):
            root = Path(tmp) / ("color" if color else "mono")
            root.mkdir()
            check(deepeel, root, color)
    print("ws scout: ok")


if __name__ == "__main__":
    main()
