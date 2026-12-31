#!/usr/bin/env python3
"""The hands-on player's pause, frame step and replay, driven through its pad file (no window)."""
import os, signal, struct, subprocess, sys, tempfile, time

exe, rom = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
with tempfile.TemporaryDirectory() as d:
    os.chdir(d)
    os.mkdir("state")

    def pad(flags, save=0, keys=0):
        with open("p.pad", "r+b" if os.path.exists("p.pad") else "wb") as f:
            f.write(struct.pack("<4I", keys, flags, save, 0))

    def frame():
        with open("f.frame", "rb") as f:
            return struct.unpack("<Q", f.read(20)[8:16])[0]

    def until(test, what):
        end = time.time() + 20
        while time.time() < end:
            if os.path.exists("f.frame") and test():
                return
            time.sleep(0.02)
        raise SystemExit("timeout: " + what)

    pad(0)
    child = subprocess.Popen(
        [exe, "nes", "explore", rom, "--jobs", "1", "--max-total", "1000000000", "--state-dir", "state", "--lean-state",
         "--no-frontier", "--live-frame", "f.frame", "--live-frame-ms", "1", "--observe", "--no-closure",
         "--no-tas-ckpt", "--random", "1", "--no-infer", "--no-spec", "--no-start-attract", "--pad-file", "p.pad"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ, DEEPEEL_PLAY_SAVE="quick.state"))
    try:
        until(lambda: frame() > 5, "the player runs")
        pad(0, 0, 0x11)
        time.sleep(0.2)
        pad(0, 0, 0x88)
        time.sleep(0.2)
        pad(2)
        time.sleep(0.5)
        held = frame()
        time.sleep(0.3)
        assert frame() == held, "a paused player advances"
        for step in (1, 2):
            pad(2 | step << 8)
            until(lambda: frame() == held + step, "frame step")
            time.sleep(0.2)
            assert frame() == held + step, "one step ran more than one frame"
        pad(2 | 2 << 8, 1)
        until(lambda: os.path.exists("quick.state"), "save while paused")
        pad(2 << 8, 1)
        until(lambda: frame() > held + 10, "resume")
        pad(2 | 2 << 8, 1)
        time.sleep(0.2)
        # replay: the same recorded pads from the same start reach the same state
        start = frame()

        def step_to(n, replay):
            pad(2 | n << 8 | replay << 24, 1, 0x22)   # the player's pad is ignored while replaying

        def saved(seq, flags, name):
            if os.path.exists("quick.state"):
                os.remove("quick.state")
            pad(flags, seq)
            until(lambda: os.path.exists("quick.state"), name)
            with open("quick.state", "rb") as f:
                return f.read()

        first = saved(2, 2 | 2 << 8, "state before replay")
        step_to(2, 1)                        # rewinds and runs one recorded frame
        until(lambda: frame() < start, "replay rewinds")
        recorded = 0
        while frame() < start:
            recorded += 1
            before = frame()
            step_to(2 + recorded, 1)
            until(lambda: frame() == before + 1, "replayed frame")
            assert recorded < 2000, "replay never reaches the end"
        assert frame() == start
        again = saved(3, 2 | (2 + recorded) << 8 | 1 << 24, "state after replay")
        assert first == again, "the replay diverged"
        child.send_signal(signal.SIGINT)
        assert child.wait(20) == 0, "stop while paused"
    finally:
        if child.poll() is None:
            child.kill()
            child.wait()
    os.chdir("/")
