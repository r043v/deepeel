#!/usr/bin/env python3
"""Campaign timelines around the native scout (docs/plans/DEEPEEL.fr.md, P6).

One synthetic Game Boy cartridge, no movie and no window:
- the campaign builds a scout, ends and builds the game;
- with a compiler that always fails it still ends on the instrumented side;
- stopped (SIGINT) while the coverage is exported, it leaves a readable union that the next run carries on.

Usage: campaign_timelines.py DEEPEEL
"""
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

DEEPEEL = str(Path(ARGS[1]).resolve())


# A safety net only: the campaign ends by itself once its work is done and the scout build has returned.
# It must stay far above the build time of a loaded host (a parallel ctest), or the run is cut before
# "native scout ready".
TIME_LIMIT = 600


def campaign(work, out, env, stop_at=None, options=()):
    """Run one campaign; SIGINT it when `stop_at` appears in its log."""
    log = work / f"{out}.log"
    command = [DEEPEEL, str(work / "c.gb"), "--out", str(work / out), "--time", str(TIME_LIMIT), *options]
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
    print(f"campaign_timelines: ok, {full} bytes observed in every timeline")


if __name__ == "__main__":
    main()
