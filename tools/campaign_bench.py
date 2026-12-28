#!/usr/bin/env python3
# campaign_bench.py: reproducible measures of the campaign supervisor and its window on generated fixtures.
#   campaign_bench.py loop    BUILD_DIR OUT_DIR [--passes N] [--renderer software|vulkan]
#   campaign_bench.py witness BUILD_DIR OUT_DIR [--passes N] [--seconds S]
#   campaign_bench.py report  TRACE.jsonl...
# "loop" plays a scripted 90 s session (two resizes; play button, save, back to the grid; tile click, load, mute, back,
# close) and prints the distribution of every traced operation. The fixture's workers find nothing that would make them
# keep a snapshot, so the bench copies the session's own quick save beside them: the tile click then has a state.
# "witness" records the bytes observed per CPU second at a fixed budget.
# Two workers: the campaign is bound to two CPUs. Raw traces stay in OUT_DIR (keep it under output/, never committed).
# Every number is an observation on this machine under its current load, not a hardware measurement.
import argparse, glob, json, os, shutil, subprocess, sys, time

SCENARIO = """\
10 resize 1000 700
20 resize 1280 800
35 button
45 key F5
50 key Escape
70 tile 1
78 key F9
82 key M
85 key Escape
90 close
"""
LOOP_FIXTURE = "fix_bankwalk.gb"
WITNESS_FIXTURES = ["fix_bankwalk.gb", "fix_bankdata.gb", "fix_gb_lock.gb"]


def environment(out, extra):
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy", DEEPEEL_NO_TAS="1", TMPDIR=out)
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    env.update(extra)
    return env


def tree_rss(root):
    """Resident bytes of a process and all its descendants."""
    parent, rss = {}, {}
    for name in os.listdir("/proc"):
        if not name.isdigit():
            continue
        try:
            with open(f"/proc/{name}/stat") as f:
                fields = f.read().rsplit(")", 1)[1].split()
        except OSError:
            continue
        parent[int(name)] = int(fields[1])
        rss[int(name)] = int(fields[21]) * os.sysconf("SC_PAGE_SIZE")
    total = 0
    for pid in parent:
        p = pid
        while p and p != root:
            p = parent.get(p, 0)
        if p == root:
            total += rss[pid]
    return total


def machine():
    out = {"load": os.getloadavg()[0]}
    try:
        with open("/proc/pressure/memory") as f:
            out["memory_full_avg10"] = float(f.readline().split()[1].split("=")[1])
    except OSError:
        pass
    return out


def inject_state(campaign_dir):
    """Gives every worker the player's quick save as a snapshot (the scheduler does not read this name)."""
    quick = os.path.join(campaign_dir, "play", "quick.state")
    for snaps in glob.glob(os.path.join(campaign_dir, "data", "r*", "snaps")):
        target = os.path.join(snaps, "s300.state")
        if os.path.isfile(quick) and not os.path.exists(target):
            shutil.copyfile(quick, target)


def campaign(build, rom, run_dir, env, arguments, wrapper=(), watch=None):
    """One campaign on two CPUs. Returns its wall time and peak total resident memory."""
    shutil.rmtree(run_dir, ignore_errors=True)
    os.makedirs(run_dir)
    cpus = sorted(os.sched_getaffinity(0))[:2]
    command = [*wrapper, "taskset", "-c", ",".join(map(str, cpus)), os.path.join(build, "deepeel"),
               os.path.join(build, "tests", rom), "--no-build", "--no-dasm", "--out", os.path.join(run_dir, "campaign"),
               *arguments]
    started, peak = time.monotonic(), 0
    with open(os.path.join(run_dir, "stderr.log"), "w") as log:
        child = subprocess.Popen(command, env=env, stdout=log, stderr=log)
        while child.poll() is None:
            peak = max(peak, tree_rss(child.pid))
            if watch:
                watch(os.path.join(run_dir, "campaign"))
            if time.monotonic() - started > 600:
                child.terminate()
            time.sleep(0.5)
    if child.returncode:
        sys.exit(f"campaign failed ({child.returncode}), see {run_dir}/stderr.log")
    return time.monotonic() - started, peak


def load_trace(path):
    events = []
    with open(path) as f:
        for line in f:
            try:
                events.append(json.loads(line))
            except ValueError:
                pass   # a process killed in the middle of a write
    return sorted(events, key=lambda e: e["t"])


def quantile(values, q):
    values = sorted(values)
    return values[min(len(values) - 1, int(q * (len(values) - 1) + 0.5))]


def distributions(events):
    series = {}
    for e in events:
        ev = e["ev"]
        if ev == "span":
            series.setdefault(e["op"], []).append(e["ms"])
        elif ev in ("merge", "upload", "first_image"):
            series.setdefault(ev, []).append(e["ms"])
        elif ev == "frame":
            series.setdefault("frame_gap_play" if e["play"] else "frame_gap_grid", []).append(e["gap"])
        elif ev == "input":
            series.setdefault("input_wait_" + e["kind"], []).append(e["age"])
    series.update(latencies(events))
    return series


def latencies(events):
    """Command -> effect seen by the supervisor. The child has no trace of its own: its read of a command is only
    visible through what it then does (the quick save written, the frame counter jumping back after a load)."""
    out, pending, frame = {}, {}, None
    for e in events:
        ev, t = e["ev"], e["t"]
        if ev in ("tile_click", "button_click"):
            source = ev.split("_")[0]
            pending = {"entry": source, "view": t, "image": t}
        elif ev == "view" and e["to"] == "play" and "view" in pending:
            out.setdefault(pending["entry"] + "_to_play_view", []).append(t - pending.pop("view"))
        elif ev == "play_command":
            if e["button"] == "save":
                pending["save_to_file"] = t
            elif e["button"] == "load":
                pending["load_to_image"] = (t, e["frame"])
        elif ev == "state_written" and "save_to_file" in pending:
            out.setdefault("save_to_file", []).append(t - pending.pop("save_to_file"))
        elif ev == "play_image":
            if "image" in pending and "view" not in pending:
                out.setdefault(pending["entry"] + "_to_play_image", []).append(t - pending.pop("image"))
            if "load_to_image" in pending and frame is not None and (e["frame"] < frame or e["frame"] > frame + 30):
                out.setdefault("load_to_image", []).append(t - pending.pop("load_to_image")[0])
            frame = e["frame"]
    return out


def report(paths):
    events_by_pass = [load_trace(p) for p in paths]
    series, counts = {}, {}
    for events in events_by_pass:
        for name, values in distributions(events).items():
            series.setdefault(name, []).extend(values)
        for e in events:
            counts[e["ev"]] = counts.get(e["ev"], 0) + 1
    print("| operation (ms) | n | p50 | p95 | p99 | max | total |")
    print("|---|---|---|---|---|---|---|")
    for name, v in sorted(series.items(), key=lambda kv: -sum(kv[1])):
        print(f"| {name} | {len(v)} | {quantile(v, .5):.2f} | {quantile(v, .95):.2f} | {quantile(v, .99):.2f} "
              f"| {max(v):.2f} | {sum(v):.0f} |")
    pauses = []
    for number, events in enumerate(events_by_pass, 1):
        spans = [e for e in events if e["ev"] == "span" and e["op"] != "supervision"]
        for e in events:
            if e["ev"] != "frame" or e["gap"] <= 100:
                continue
            inside = [s for s in spans if s["t"] > e["t"] - e["gap"] and s["t"] - s["ms"] < e["t"]]
            top = max(inside, key=lambda s: s["ms"], default=None)
            pauses.append((e["gap"], number, f"{top['op']} {top['ms']:.0f} ms" if top else "no traced operation"))
    print(f"\n{len(pauses)} presentation gaps over 100 ms; the ten longest (ms, pass, longest operation inside):")
    for gap, number, what in sorted(pauses, reverse=True)[:10]:
        print(f"- {gap:.0f}, pass {number}: {what}")
    print("\nevents: " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=("loop", "witness", "report"))
    parser.add_argument("paths", nargs="+")
    parser.add_argument("--passes", type=int, default=3)
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--renderer", choices=("software", "vulkan"), default="software")
    parser.add_argument("--memory-cap", default="1500M")
    a = parser.parse_args()
    if a.mode == "report":
        return report(a.paths)
    build, out = map(os.path.abspath, a.paths)
    os.makedirs(out, exist_ok=True)
    wrapper = []
    if shutil.which("systemd-run"):
        wrapper = ["systemd-run", "--user", "--scope", "-q", "--slice=claude.slice", "-p", "MemoryMax=" + a.memory_cap, "nice"]
    if a.mode == "witness":
        print("| fixture | pass | observed bytes | CPU s | bytes per CPU s | seconds to final coverage | peak RSS MiB "
              "| load | memory full % |")
        print("|---|---|---|---|---|---|---|---|---|")
        for rom in WITNESS_FIXTURES:
            for number in range(1, a.passes + 1):
                run = os.path.join(out, f"witness-{rom}-{number}")
                trace = os.path.join(run, "trace.jsonl")
                env = environment(out, {"DEEPEEL_NO_WINDOW": "1", "DEEPEEL_CAMPAIGN_TRACE": trace})
                before = machine()
                _, peak = campaign(build, rom, run, env, ["--time", str(a.seconds)], wrapper)
                events = load_trace(trace)
                end = next(e for e in events if e["ev"] == "bilan")
                reached = next(e["t"] for e in events if e["ev"] in ("coverage", "bilan") and e["observed"] == end["observed"])
                cpu = end["children_cpu_s"] + end["supervisor_cpu_s"]
                print(f"| {rom} | {number} | {end['observed']} | {cpu:.1f} | {end['observed'] / cpu:.1f} "
                      f"| {(reached - events[0]['t']) / 1000:.1f} | {peak >> 20} | {before['load']:.1f} "
                      f"| {before.get('memory_full_avg10', 0):.0f} |")
        return
    script = os.path.join(out, "scenario.txt")
    with open(script, "w") as f:
        f.write(SCENARIO)
    traces = []
    for number in range(1, a.passes + 1):
        run = os.path.join(out, f"loop-{a.renderer}-{number}")
        trace = os.path.join(run, "trace.jsonl")
        extra = {"DEEPEEL_CAMPAIGN_TRACE": trace, "DEEPEEL_CAMPAIGN_SCRIPT": script}
        runner = list(wrapper)
        if a.renderer == "vulkan":   # a private X server: nothing appears on the user's screen
            runner += ["xvfb-run", "-a", "-s", "-screen 0 1920x1080x24", "env", "SDL_VIDEODRIVER=x11",
                       "SDL_RENDER_DRIVER=vulkan"]
        before = machine()
        seconds, peak = campaign(build, LOOP_FIXTURE, run, environment(out, extra), ["--time", "150"], runner, inject_state)
        with open(os.path.join(run, "stderr.log")) as f:
            vulkan = "deepeel: Vulkan renderer" in f.read()
        if a.renderer == "vulkan" and not vulkan:
            sys.exit("the Vulkan renderer was not selected, see " + run)
        print(f"pass {number}: {seconds:.0f} s, renderer {a.renderer}, peak total RSS {peak >> 20} MiB, "
              f"load {before['load']:.1f} -> {machine()['load']:.1f}, memory pressure full "
              f"{before.get('memory_full_avg10', 0):.0f} -> {machine().get('memory_full_avg10', 0):.0f} %")
        traces.append(trace)
    print()
    report(traces)


if __name__ == "__main__":
    main()
