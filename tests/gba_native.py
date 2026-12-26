"""The code compiled while the program runs must execute like the core, including across EWRAM rewrites.

Every instruction gets a step compiled (gba_native.cpp); the differential checker separately exercises long blocks."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time
import zipfile

tool, fixtures = sys.argv[1:]
rom = Path(fixtures) / "fix_gba_native.gba"


def run(native, jobs):
    with tempfile.TemporaryDirectory() as work:
        env = os.environ.copy()
        env.pop("DP_GBA_NO_NATIVE", None)
        if not native:
            env["DP_GBA_NO_NATIVE"] = "1"
        options = ["--play-frames", "120"] if jobs == 2 else []
        start = time.monotonic()
        result = subprocess.run(
            [tool, "gba", "explore", rom, "--jobs", str(jobs), "--random", "0",
             "--observe", "--no-closure", "--attract-frames", "120",
             *options, "--ram-profile", "words", "--code", "map"],
            env=env, cwd=work, capture_output=True, text=True, check=True)
        log = result.stderr
        print(native, jobs, time.monotonic() - start, log)
        if native:
            assert re.search(r"module=1 units=[1-9]", log), log
            # one machine that ran: its compiled steps, blocks, the steps it left to the core meanwhile
            assert len(re.findall(r"steps=[1-9]\d* blocks=\d+ instructions=\d+ core=[1-9]\d* bios=\d+ rewritten=\d+", log)) == jobs, log
            assert "module=2 " in log, log   # the code rewritten in EWRAM is compiled while the machine runs
        else:
            assert "gba native:" not in log
        words = Path(work, "words").read_text()
        assert "e2833001" in words and "e2833002" in words, words
        return words, Path(work, "map").read_text()


reference = run(False, 1)
assert run(True, 1) == reference
assert run(True, 2) == run(False, 2) == reference

# Save the register file and memory twice during a synthetic input session,
# then start another process with its own page store at the earlier snapshot.
with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    movie = root / "idle.bk2"
    with zipfile.ZipFile(movie, "w") as z:
        z.writestr("Header.txt", "MovieVersion BizHawk v2.0.0\nPlatform GBA\n")
        z.writestr("Input Log.txt", "[Input]\nLogKey:#Up|Down|Left|Right|Start|Select|B|A|L|R|Power|\n"
                   + "|...........|\n" * 121 + "[/Input]\n")
    args = [tool, "gba", "explore", rom, "--jobs", "1", "--random", "0", "--observe", "--no-closure"]
    env = os.environ.copy()
    env.pop("DP_GBA_NO_NATIVE", None)
    for name in ("live", "ref"):
        folder = root / name
        folder.mkdir()
        subprocess.run(args + ["--tas", movie, "--tas-emu", "BizHawk 2.8", "--no-sessions",
                       "--no-start-attract", "--snap-every", "40", "--snap-dir", folder,
                       "--state-dir", folder / "pages"], env=env, check=True, cwd=root, capture_output=True)
        env["DP_GBA_NO_NATIVE"] = "1"
    for frame in (40, 80, 120):
        # GbaBus begins with r0-r15 and CPSR. Host pointers further on differ.
        state = f"s{frame}.state"
        assert (root / "live" / state).read_bytes()[:68] == (root / "ref" / state).read_bytes()[:68]
    env.pop("DP_GBA_NO_NATIVE")
    resumed = subprocess.run(args + ["--from-state", root / "live/s40.state", "--state-dir", root / "fresh",
                             "--attract-frames", "100"], env=env, check=True, cwd=root, capture_output=True, text=True)
    assert re.search(r"steps=[1-9]", resumed.stderr), resumed.stderr

# Exercise the exploration queue as well as uninterrupted sessions. The
# cartridge enables IRQ forks, the multiboot takes a forced conditional edge.
def explore(name, native):
    with tempfile.TemporaryDirectory() as work:
        env = os.environ.copy()
        env.pop("DP_GBA_NO_NATIVE", None)
        if not native:
            env["DP_GBA_NO_NATIVE"] = "1"
        result = subprocess.run(
            [tool, "gba", "explore", Path(fixtures) / name, "--jobs", "1",
             "--random", "0", "--max-total", "5000000", "--max-steps", "50000",
             "--visits-per-pc", "0", "--no-closure", "--attract-frames", "20",
             "--ram-profile", "words", "--code", "map"],
            env=env, cwd=work, capture_output=True, text=True, check=True)
        if native:
            assert re.search(r"steps=[1-9]\d* blocks=\d+", result.stderr), result.stderr
        words = Path(work, "words").read_text()
        if name == "fix_gba_branch.gba":
            assert re.search(r"IRQ forks [1-9]", result.stdout), result.stdout
        else:
            assert "100 4 forced arm eafffff9" in words, words
        return result.stdout, words, Path(work, "map").read_text()


for name in ("fix_gba_native.gba", "fix_gba_branch.gba"):
    assert explore(name, False) == explore(name, True)
