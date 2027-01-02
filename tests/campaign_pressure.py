#!/usr/bin/env python3
"""Campaign admission under simulated IO and swap pressure, on two fork explorations running at once
(docs/plans/DEEPEEL.fr.md, P2).

A generated Game Boy cartridge never reaches a state twice.  A first campaign is interrupted at once and its stack is
rewritten to hold two fork explorations only.  The resumed campaign then meets:
- IO pressure (DEEPEEL_IO_PRESSURE_FILE): one fork is suspended, never both; between the two thresholds nothing
  changes; under the lower one it resumes and is still alive;
- memory short with swap growing (DEEPEEL_LOW_MEM_FILE, DEEPEEL_SWAP_FILE): one fork is killed and queued again,
  nothing starts while memory stays short, and it starts once when the memory is back;
- no room left on the disk (DEEPEEL_DISK_FREE_FILE): the campaign stops by itself.
No task may disappear.  The trace gives what a suspended fork keeps and what a killed one had spent.

Usage: campaign_pressure.py DEEPEEL
"""
import json
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.argv, ARGS = [sys.argv[0], sys.argv[1]], sys.argv  # native_film reads the binary at import
import native_film  # noqa: E402

DEEPEEL = str(Path(ARGS[1]).resolve())
FORK = "2"   # K_FORK in the stack file


def cartridge(path):
    rom = bytearray(0x8000)
    rom[0x100:0x104] = bytes.fromhex("00c35001")
    rom[0x104:0x134] = native_film.NINTENDO_LOGO
    code = bytearray.fromhex("3e10e000f000f0004f")   # the action buttons, in c
    for i in range(8):
        code += bytes([0xCB, 0x41 + 8 * i, 0x28, 0x04, 0x21, 2 * i, 0xC0, 0x34])   # bit i,c: count on that side only
    code += bytes.fromhex("2120c034200323342000" "23" "c35001")   # a counter no path repeats, then again
    rom[0x150:0x150 + len(code)] = code
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


class Campaign:
    def __init__(self, work, out, seconds, extra):
        self.trace = work / f"{out}.{time.monotonic_ns()}.jsonl"
        self.log = work / f"{self.trace.stem}.log"
        env = dict(os.environ, DEEPEEL_NO_TAS="1", DEEPEEL_NO_WINDOW="1", DEEPEEL_START_WAIT="0",
                   DEEPEEL_SCOUT_AFTER="100000", SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
                   DEEPEEL_CAMPAIGN_TRACE=str(self.trace), TMPDIR=str(work), **extra)
        for name in ("DISPLAY", "WAYLAND_DISPLAY"):
            env.pop(name, None)
        cpus = sorted(os.sched_getaffinity(0))[:8]   # room for two forks
        with open(self.log, "w") as f:
            self.child = subprocess.Popen(
                [DEEPEEL, str(work / "p.gb"), "--no-build", "--no-dasm", "--out", str(work / out), "--time", str(seconds)],
                cwd=work, env=env, stdout=f, stderr=f, preexec_fn=lambda: os.sched_setaffinity(0, cpus))

    def events(self, **match):
        out = []
        if self.trace.exists():
            for line in self.trace.read_text().splitlines():
                try:
                    event = json.loads(line)
                except ValueError:
                    continue
                if all(event.get(k) == v for k, v in match.items()):
                    out.append(event)
        return out

    def wait(self, what, ready, seconds=40):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            value = ready()
            if value:
                return value
            assert self.child.poll() is None, f"campaign gone before {what}\n{self.log.read_text()[-3000:]}"
            time.sleep(0.1)
        raise AssertionError(f"{what}: not seen\n{self.log.read_text()[-3000:]}")

    def stop(self):
        if self.child.poll() is None:
            self.child.send_signal(signal.SIGINT)
        try:
            assert self.child.wait(timeout=120) == 0, self.log.read_text()[-3000:]
        finally:
            if self.child.poll() is None:
                self.child.kill()


def process_state(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().rsplit(") ", 1)[1].split()[0]
    except OSError:
        return "gone"


def two_forks(stack):
    """The stack keeps two copies of the fork exploration from power-on, and nothing else waits."""
    lines = stack.read_text().splitlines()
    nxt = next(line for line in lines if line.startswith("next\t")).split("\t")
    uid = int(nxt[1])
    task = lambda u: "\t".join(["task", FORK, "0", "0", "0", "0", "0", "0", "0", "0", "power-on", "", "0", str(u), "0"])
    nxt[1] = str(uid + 2)
    kept = ["\t".join(nxt) if line.startswith("next\t") else line for line in lines if not line.startswith("task\t")]
    stack.write_text("\n".join(kept + [task(uid), task(uid + 1)]) + "\n")
    return {uid, uid + 1}


def scenario(work):
    cartridge(work / "p.gb")
    first = Campaign(work, "c", 60, {})
    try:
        first.wait("the first launch", lambda: first.events(ev="launch"))
    finally:
        first.stop()
    forks = two_forks(work / "c" / "stack.tsv")

    io, low, swap, disk = work / "io", work / "low", work / "swap", work / "disk"
    io.write_text("0\n")
    swap.write_text("0\n")
    run = Campaign(work, "c", 150, {"DEEPEEL_IO_PRESSURE_FILE": str(io), "DEEPEEL_LOW_MEM_FILE": str(low),
                                    "DEEPEEL_SWAP_FILE": str(swap), "DEEPEEL_DISK_FREE_FILE": str(disk),
                                    "DEEPEEL_FORK_ATTRACT": "1"})
    try:
        def both():
            found = {e["uid"]: e["pid"] for e in run.events(ev="launch", kind="fork")}
            return found if forks <= set(found) else None
        pids = run.wait("two forks at once", both)
        time.sleep(1.5)
        assert all(process_state(pids[u]) not in ("gone", "T", "Z") for u in forks), "both forks run"

        io.write_text("80\n")
        paused = run.wait("a suspended fork", lambda: run.events(ev="pause", what="paused"))[0]
        time.sleep(2.5)
        assert len(run.events(ev="pause")) == 1, "one fork stays active"
        stopped, = forks & {paused["uid"]}
        active, = forks - {stopped}
        assert process_state(pids[stopped]) == "T", process_state(pids[stopped])
        assert process_state(pids[active]) not in ("T", "Z", "gone")
        io.write_text("25\n")   # between the thresholds
        time.sleep(2.0)
        assert len(run.events(ev="pause")) == 1 and process_state(pids[stopped]) == "T"
        io.write_text("5\n")
        run.wait("the resume", lambda: run.events(ev="pause", what="resumed"))
        time.sleep(2.0)
        assert all(process_state(pids[u]) not in ("gone", "T", "Z") for u in forks), "the resumed fork goes on"

        # memory between the kill and the admission thresholds: only the growing swap evicts
        meminfo = dict(line.split(":", 1) for line in Path("/proc/meminfo").read_text().splitlines())
        reserve = max(int(meminfo["MemTotal"].split()[0]) // 1024 // 4, 3072)
        low.write_text(f"{reserve * 3 // 4}\n")
        time.sleep(2.0)
        assert not run.events(ev="end", why="killed: memory pressure"), "short of memory alone evicts nothing"
        swap.write_text("1024\n")
        killed = run.wait("an eviction", lambda: run.events(ev="end", why="killed: memory pressure"))[0]
        launched = len(run.events(ev="launch"))
        time.sleep(4.0)
        assert len(run.events(ev="end", why="killed: memory pressure")) == 1, "one eviction for one rise of the swap"
        assert len(run.events(ev="launch")) == launched, "nothing starts while memory stays short"
        low.unlink()
        again = run.wait("the evicted fork again", lambda: [e for e in run.events(ev="launch", kind="fork")
                                                            if e["uid"] == killed["requeued"]])[0]
        assert again["parent"] == killed["uid"]
        time.sleep(3.0)
        assert len(run.events(ev="launch", kind="fork")) == 3, "no eviction and relaunch in turn"
        disk.write_text("512\n")   # under the floor: the campaign ends by itself, long before its time limit
        assert run.child.wait(timeout=60) == 0, run.log.read_text()[-3000:]
        assert "disk full" in run.log.read_text()
    finally:
        run.stop()
    account, = run.events(ev="bilan")
    assert account["killed"] == 1 and account["refused"] == 0 and account["unattributed"] == 0, account
    waiting = {int(v[13]) for v in (line.split("\t") for line in (work / "c" / "stack.tsv").read_text().splitlines())
               if v[0] == "task" and v[2] == "0"}
    created = forks | {e["uid"] for e in run.events(ev="task") if e["what"] in ("new", "deferred")}
    finished = {e["uid"] for e in run.events(ev="end") if not e["why"].startswith("campaign stop")}
    assert not created - finished - waiting, f"tasks gone without a trace: {sorted(created - finished - waiting)}"
    print(f"suspended fork: keeps {paused['rss'] >> 20} MiB, no work lost; "
          f"killed fork: frees {killed['rss'] >> 20} MiB at once, loses {killed['cpu_s']:.1f} CPU s")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="deepeel-pressure-") as directory:
        scenario(Path(directory))
    print("campaign pressure: passed")
