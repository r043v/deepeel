#!/usr/bin/env python3
"""Campaign timelines around the native scout (docs/plans/DEEPEEL.fr.md, P6).

Synthetic Game Boy cartridges, no window:
- without a movie, the campaign builds a scout, ends and builds the game;
- with a compiler that always fails it still ends on the instrumented side;
- stopped (SIGINT) while the coverage is exported, it leaves a readable union that the next run carries on;
- native passes that find nothing end the native side after eight of them, passes cut by the stop not counted;
- code found after the first build (indirect jumps from the pad) gets the game built again;
- a movie played to its end is recorded as such, and one cut by the end of the campaign is replayed by the next.
The movies come with a hand made TASVideos base: --movie-file needs the base to name the emulator.

Usage: campaign_timelines.py DEEPEEL
"""
import hashlib
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.argv, ARGS = [sys.argv[0], sys.argv[1], sys.argv[1]], sys.argv  # cov_loop reads the binary at import
from gb_campaign import cartridge  # noqa: E402
import native_film  # noqa: E402

DEEPEEL = str(Path(ARGS[1]).resolve())


# A safety net only: the campaign ends by itself once its work is done and the scout build has returned.
# It must stay far above the build time of a loaded host (a parallel ctest), or the run is cut before
# "native scout ready".
TIME_LIMIT = 600


def campaign(work, out, env, stop_at=None, options=()):
    """Run one campaign; SIGINT it when `stop_at` appears in its log."""
    log = work / f"{out}.log"
    rom = work / "c.gb"
    if options and str(options[0]).endswith(".gb"):
        rom, options = options[0], options[1:]
    command = [DEEPEEL, str(rom), "--out", str(work / out), "--time", str(TIME_LIMIT), *map(str, options)]
    with log.open("w") as sink:
        child = subprocess.Popen(command, stdout=sink, stderr=subprocess.STDOUT, cwd=work, env=env)
        deadline = time.monotonic() + TIME_LIMIT + 60
        while stop_at and child.poll() is None and time.monotonic() < deadline:
            if stop_at in log.read_text(errors="replace"):
                child.send_signal(signal.SIGINT)
                stop_at = None
            time.sleep(0.02)
        try:
            code = child.wait(max(1, deadline - time.monotonic()))
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()
            raise AssertionError(f"{out}: the campaign does not end\n{log.read_text(errors='replace')[-3000:]}")
    return code, log.read_text(errors="replace"), stop_at


def indirect(path):
    """The buttons held choose one of 16 routines through JP HL: only inputs reveal fifteen of them."""
    rom = bytearray(0x8000)
    rom[0x100:0x104] = bytes.fromhex("00c35001")
    rom[0x104:0x134] = native_film.NINTENDO_LOGO
    code = bytes.fromhex("3e10e000f000f0002fe60fcb376f2604e9")
    rom[0x150:0x150 + len(code)] = code
    for n in range(16):
        rom[0x400 + 16 * n:0x407 + 16 * n] = bytes([0x3E, n, 0xE0, 0x80, 0xC3, 0x50, 0x01])
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def film(work, name, frames):
    """The cartridge of native_film.py and a movie of `frames` frames pressing A."""
    native_film.FRAMES = frames
    movie, _ = native_film.gb(work / f"{name}.gb")
    return work / f"{name}.gb", movie


def tasdb(root, rom, frame_counts):
    """A TASVideos base that knows one submission of `rom` per length."""
    for part in ("games", "pubs", "subs"):
        (root / part).mkdir(parents=True, exist_ok=True)
    sha1 = hashlib.sha1(rom.read_bytes()).hexdigest()
    (root / "systems.tsv").write_text("1\tGB\tfixture\n")
    (root / "games" / "GB.tsv").write_text(f"7\t8\t-\t{sha1}\tU\t\tfix\tFix\n")
    (root / "pubs" / "GB.tsv").write_text("")
    (root / "subs" / "GB.tsv").write_text("".join(
        f"{90 + i}\t0\t7\t8\tNew\t{frames}\t5\tfixture\t2024\tbk2\tfix\ttitle\n"
        for i, frames in enumerate(frame_counts)))


def account(text):
    """What the campaign itself said, without the status lines and the build that follows."""
    return "\n".join(line for line in text.splitlines() if line.startswith("deepeel auto"))[-6000:]


def observed(text):
    line = next(line for line in reversed(text.splitlines()) if "ROM bytes observed" in line)
    return int(line.split("ROM bytes observed")[1].split()[0])


def main():
    with tempfile.TemporaryDirectory(prefix="campaign_timelines_") as tmp:
        work = Path(tmp)
        cartridge(work / "c.gb", 0)
        env = dict(os.environ, DEEPEEL_NO_WINDOW="1", DEEPEEL_NO_TAS="1", DEEPEEL_SCOUT_AFTER="3",
                   SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")

        code, text, _ = campaign(work, "plain", env)
        assert code == 0 and "native scout ready" in text and "deepeel auto: finished" in text, text[-3000:]
        full = observed(text)
        assert full > 0
        # with no window too, the attract draws enough to leave the state the random runs start from
        assert (work / "plain" / "start.state").exists(), text[-3000:]

        indirect(work / "jump.gb")
        again = dict(env, DEEPEEL_SCOUT_AFTER="0", DEEPEEL_SCOUT_REGROW="1,0", DEEPEEL_NO_LIVE_MERGE="1")
        code, text, _ = campaign(work, "grown", again, options=(work / "jump.gb", "--time", 90))
        assert code == 0 and "deepeel auto: finished" in text, text[-3000:]
        assert text.count("native scout ready") >= 2, "no rebuild after new code\n" + text[-3000:]

        rom, short = film(work, "film", 120)
        _, long = film(work, "endless", 3_000_000)
        tasdb(work / "tasdb", rom, (120, 3_000_000))
        films = dict(env, DEEPEEL_TASDB=str(work / "tasdb"), DEEPEEL_TAS_EMU="fixture")
        # its native passes find nothing and run to their deadline: dry ones
        code, text, _ = campaign(work, "finished", films, options=(rom, "--movie-file", short, "--time", 150))
        assert code == 0 and "\tok\t" in (work / "finished" / "movies.txt").read_text(), text[-3000:]
        assert "native passes without new code" in text.split("--time 150 reached")[0], "no dry scout\n" + text[-3000:]
        for run in ("cut", "replayed"):
            code, text, _ = campaign(work, "endless", films, options=(work / "endless.gb", "--movie-file", long, "--time", 20))
            assert code == 0 and "interrupted (replayed at the next start)" in text, f"{run}: exit {code}\n" + account(text)
            assert "native passes without new code" not in text, f"{run}: a stopped pass counted as dry\n" + text[-3000:]

        broken = dict(env, M0BOY_CC="/bin/false", M0BOY_CXX="/bin/false")
        code, text, _ = campaign(work, "broken", broken)
        assert "native scout ready" not in text and "deepeel auto: finished" in text, text[-3000:]
        assert observed(text) == full, f"broken build: {observed(text)} bytes, {full} with the scout"

        code, text, unsent = campaign(work, "stopped", env, stop_at="static inference on merged coverage")
        assert unsent is None, "the export was never seen"
        union = work / "stopped" / "coverage.bin"
        assert union.is_file() and union.stat().st_size, text[-3000:]
        code, text, _ = campaign(work, "stopped", env)
        assert code == 0 and "deepeel auto: finished" in text and observed(text) == full, text[-3000:]
    print(f"campaign_timelines: ok, {full} bytes observed by the plain, broken and stopped timelines")


if __name__ == "__main__":
    main()
