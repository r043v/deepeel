#!/usr/bin/env python3
"""The published native scout is reused by the next run of the same inputs, and only of the same inputs
(docs/plans/DEEPEEL.fr.md, P6): signature, refusals with their reason, and the cost report.

Usage: scout_reuse.py DEEPEEL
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
REUSED = "native scout reused from the previous run"


def campaign(work, env, stop_at):
    """Run the campaign and interrupt it when `stop_at` shows, so that the next call resumes it."""
    log = work / "run.log"
    with log.open("w") as sink:
        child = subprocess.Popen([DEEPEEL, str(work / "c.gb"), "--out", str(work / "out"), "--time", "60"], stdout=sink,
                                 stderr=subprocess.STDOUT, cwd=work, env=env)
        deadline = time.monotonic() + 300
        while child.poll() is None and stop_at not in log.read_text(errors="replace") and time.monotonic() < deadline:
            time.sleep(0.02)
        if child.poll() is None:
            child.send_signal(signal.SIGINT)
        try:
            child.wait(120)
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()
    text = log.read_text(errors="replace")
    assert stop_at in text, text[-3000:]
    return text


def main():
    with tempfile.TemporaryDirectory(prefix="scout_reuse_") as tmp:
        work = Path(tmp)
        cartridge(work / "c.gb", 0)
        env = dict(os.environ, DEEPEEL_NO_WINDOW="1", DEEPEEL_NO_TAS="1", DEEPEEL_SCOUT_AFTER="3",
                   SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
        good, sig = work / "out" / "scout.good", work / "out" / "scout.good.sig"

        text = campaign(work, env, "native scout ready")
        assert REUSED not in text and good.is_file() and sig.is_file(), text[-3000:]
        assert "native scout cost: " in text and "amortization: " in text, text[-3000:]
        signed = sig.read_text()
        assert all(f"\n{key} " in signed for key in ("revision", "rom", "system", "platform", "bios", "options", "compiler",
                                                     "binary", "code")), signed

        text = campaign(work, env, REUSED)
        assert "building a native scout" not in text.split(REUSED)[0], text[-3000:]
        assert "(first binary reused)" in text, text[-3000:]

        with good.open("ab") as f:
            f.write(b"x")
        campaign(work, env, "not reused: binary not the signed one")

        campaign(work, dict(env, M0BOY_CC="/bin/false", M0BOY_CXX="/bin/false"), "not reused: other compiler")
    print("scout_reuse: ok")


if __name__ == "__main__":
    main()
