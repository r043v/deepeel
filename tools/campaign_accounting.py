#!/usr/bin/env python3
# campaign_accounting.py: the campaign's account of its tasks and observed bytes under imposed events, on a generated
# fixture:  campaign_accounting.py BUILD_DIR WORK_DIR
#   run 1  --unbounded with a stack of five items, every live delta held back until the child ends, one child killed,
#          the campaign interrupted;
#   run 2  the same directory: resumed, and left to its time limit;
#   run 3  another directory where the merged coverage cannot be written.
# Checked: no task disappears (each one is finished, pending, on disk or reported failed), nothing is refused, every
# observed byte is attributed, the union survives the stop, and a failed save loses nothing it claims.
import glob, json, os, shutil, signal, subprocess, sys, time

build, work = map(os.path.abspath, sys.argv[1:3])
exe, rom = os.path.join(build, "deepeel"), os.path.join(build, "tests", "fix_bankwalk.gb")
failures = []


def check(condition, message):
    if not condition:
        failures.append(message)
        print("FAILED:", message)


def events(path):
    out = []
    if os.path.exists(path):
        with open(path) as f:
            for line in f:
                try:
                    out.append(json.loads(line))
                except ValueError:
                    pass
    return out


def environment(extra):
    env = dict(os.environ, DEEPEEL_NO_TAS="1", DEEPEEL_NO_WINDOW="1", DEEPEEL_START_WAIT="0", SDL_AUDIODRIVER="dummy",
               SDL_VIDEODRIVER="dummy", TMPDIR=work)
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    env.update(extra)
    return env


def run(name, directory, seconds, extra, arguments=(), during=None):
    trace = os.path.join(work, name + ".jsonl")
    log = os.path.join(work, name + ".log")
    command = [exe, rom, "--no-build", "--no-dasm", "--out", directory, "--time", str(seconds), *arguments]
    affinity = sorted(os.sched_getaffinity(0))[:2]
    with open(log, "w") as f:
        child = subprocess.Popen(command, env=environment(dict(extra, DEEPEEL_CAMPAIGN_TRACE=trace)), stdout=f, stderr=f,
                                 preexec_fn=lambda: os.sched_setaffinity(0, affinity))
        started = time.monotonic()
        while child.poll() is None:
            if during:
                during(child, events(trace), time.monotonic() - started)
            if time.monotonic() - started > seconds + 240:
                child.kill()
            time.sleep(0.2)
    with open(log) as f:
        return child.returncode, events(trace), f.read()


def bilan(trace, name):
    found = [e for e in trace if e["ev"] == "bilan"]
    check(len(found) == 1, f"{name}: one final account")
    return found[-1] if found else None


def saved_uids(directory):
    """Identities of the items still waiting, in the stack file and in its overflow."""
    waiting, offset = set(), 0
    path = os.path.join(directory, "stack.tsv")
    with open(path) as f:
        for line in f:
            v = line.rstrip("\n").split("\t")
            if v[0] == "spill":
                offset = int(v[1])
            elif v[0] == "task" and v[2] == "0":
                waiting.add(int(v[13]))
    if os.path.exists(path + ".overflow"):
        with open(path + ".overflow", "rb") as f:
            f.seek(offset)
            for line in f.read().decode().split("\n"):
                v = line.split("\t")
                if v[0] == "task" and len(v) == 15:
                    waiting.add(int(v[13]))
    return waiting


shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
out = os.path.join(work, "resumed")
imposed = {"DEEPEEL_STACK_MAX": "5", "DEEPEEL_NO_LIVE_MERGE": "1"}
state = {}


def interrupt(child, trace, elapsed):
    """Kills one pad child, then interrupts the campaign once several others have ended."""
    launches = [e for e in trace if e["ev"] == "launch" and e["kind"] == "random"]
    if launches and "killed" not in state:
        state["killed"] = launches[0]["uid"]
        try:
            os.kill(launches[0]["pid"], signal.SIGKILL)   # a process of the campaign this test started
        except ProcessLookupError:
            pass
    ended = sum(e["ev"] == "end" and e["why"] == "done" and e["kind"] == "random" for e in trace)
    if (ended >= 3 or elapsed > 150) and "stopped" not in state:
        state["stopped"] = True
        child.send_signal(signal.SIGINT)


code1, trace1, log1 = run("run1", out, 200, imposed, ["--unbounded"], interrupt)
check(code1 == 0, f"run 1 ends cleanly ({code1})")
first = bilan(trace1, "run 1")
check("stopped" in state and "killed" in state, "run 1 reached its imposed events")
code2, trace2, log2 = run("run2", out, 25, imposed, ["--unbounded"])
check(code2 == 0, f"run 2 ends cleanly ({code2})")
second = bilan(trace2, "run 2")
for name, account in (("run 1", first), ("run 2", second)):
    if not account:
        continue
    check(account["refused"] == 0, f"{name}: nothing refused ({account['refused']})")
    check(account["unattributed"] == 0, f"{name}: every observed byte attributed ({account['unattributed']})")
    check(account["saved"] == 1, f"{name}: saved")
    ended = sum(account[k] for k in ("done", "stopped", "failed", "killed", "capped"))
    check(account["launched"] == ended, f"{name}: every launched task ended once ({account['launched']} / {ended})")
if first and second:
    check(first["deferred"] > 0, "run 1 filled the stack and deferred to disk")
    check(second["refilled"] > 0, "the deferred items were read back")
    check(second["load"] == first["observed"], f"same union after the resume ({first['observed']} / {second['load']})")
    check(second["observed"] >= second["load"], "the resumed run loses no byte")
    check(first["failed"] == 1, f"run 1 reports the killed child ({first['failed']})")
    both = trace1 + trace2
    created = {e["uid"] for e in both if e["ev"] == "task" and e["what"] in ("new", "deferred")}
    finished = {e["uid"] for e in both if e["ev"] == "end" and not e["why"].startswith("campaign stop")}
    waiting = saved_uids(out)
    lost = created - finished - waiting
    check(not lost, f"tasks gone without a trace: {sorted(lost)}")
    check(state.get("killed") in finished, "the killed task is accounted for")
    print(f"{len(created)} tasks: {len(created & finished)} ended, {len(created & waiting)} waiting; "
          f"deferred {second['deferred']}, read back {second['refilled']}; observed {first['observed']} -> {second['observed']} bytes; "
          f"late merges {sum(e['ev'] == 'merge' for e in both)} (expected 0: every delta at the end)")

# A directory in the way of the temporary file: the merged coverage cannot be written.
full = os.path.join(work, "unwritable")
os.makedirs(os.path.join(full, "coverage.bin.tmp"))
code3, trace3, log3 = run("run3", full, 20, {})
check(code3 == 1, f"run 3 reports its failed save in the exit status ({code3})")
check("cannot write" in log3, "run 3 says what could not be written")
check(not os.path.exists(os.path.join(full, "stack.tsv")), "the stack claims no work whose bytes are not on disk")
with open(os.path.join(full, "fix_bankwalk.state")) as f:
    check("status interrupted" in f.read(), "run 3 is not marked complete")
check(glob.glob(os.path.join(full, "data", "*", "state", "coverage.bin")), "the children's coverage is kept")

# A machine that indexes less than the file (the PRG of a NES ROM): its coverage is merged, not refused.
rom = os.path.join(build, "tests", "fix_nes_cells.nes")
code4, trace4, log4 = run("run4", os.path.join(work, "nes"), 8, {})
account = bilan(trace4, "run 4")
check(code4 == 0 and account and account["observed"] > 0, f"run 4 counts the bytes of a NES ROM ({code4})")

# Memory pressure, simulated: slots are reclaimed, nothing is lost, admission resumes once the memory is back.
rom = os.path.join(build, "tests", "fix_bankwalk.gb")
low, out5 = os.path.join(work, "low-memory"), os.path.join(work, "pressure")
pressure = {}


def squeeze(child, trace, elapsed):
    if "on" not in pressure and elapsed > 4 and any(e["ev"] == "task" for e in trace):
        pressure["on"] = elapsed
        open(low, "w").close()
    elif "on" in pressure and "off" not in pressure and elapsed > pressure["on"] + 4:
        pressure["off"] = len(trace)
        os.unlink(low)


code5, trace5, log5 = run("run5", out5, 30, {"DEEPEEL_LOW_MEM_FILE": low}, during=squeeze)
account = bilan(trace5, "run 5")
check(code5 == 0 and account, f"run 5 survives the memory pressure ({code5})")
if "available" in log5:   # a slot was reclaimed: at least two were running
    created = {e["uid"] for e in trace5 if e["ev"] == "task" and e["what"] in ("new", "deferred")}
    finished = {e["uid"] for e in trace5 if e["ev"] == "end" and not e["why"].startswith("campaign stop")}
    lost = created - finished - saved_uids(out5)
    check(not lost, f"run 5: tasks gone without a trace: {sorted(lost)}")
    print("memory pressure: a slot reclaimed, no task lost")
else:
    check(False, "run 5: the simulated pressure reclaimed no slot")

print("campaign accounting:", "FAILED" if failures else "passed")
sys.exit(1 if failures else 0)
