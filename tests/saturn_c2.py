#!/usr/bin/env python3
"""Saturn C2: kernel frontier equivalence across interruption, resume and forced spool."""
import json
import os
import pathlib
import re
import statistics
import struct
import subprocess
import sys
import tempfile
import time

LOAD = "0x06004000"
FRONTIER_MAGIC = 0x31524644


def explore(exe, fixture, common, extra, state, summary, cov):
    command = [exe, "saturn", "explore", fixture] + common + extra + [
        "--state-dir", str(state), "--summary", str(summary), "--cov", str(cov)
    ]
    done = subprocess.run(command, capture_output=True, text=True, timeout=180)
    assert done.returncode == 0, " ".join(command) + "\n" + done.stdout + done.stderr
    return done.stdout + done.stderr


def spool_counts(text):
    match = re.search(r"spool: (\d+) states spilled to disk, (\d+) left unexplored", text)
    assert match, text
    return int(match.group(1)), int(match.group(2))


def frontier_counts(text):
    match = re.search(r"frontier: (\d+) states resumed, (\d+) saved", text)
    return (int(match.group(1)), int(match.group(2))) if match else (0, 0)


def read_summary(path):
    return json.loads(pathlib.Path(path).read_text())


def starts(summary):
    return {(row["index"], row["natural"], row["forced"]) for row in summary["instruction_starts"]}


def cov_flags(path):
    flags = {}
    for line in pathlib.Path(path).read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        bank, offset, value, _hits = line.split()
        flags[(int(bank, 16), int(offset, 16))] = int(value, 16)
    return flags


def frontier_pcs(path):
    data = pathlib.Path(path).read_bytes()
    magic, state_size, count = struct.unpack_from("=III", data, 0)
    assert magic == FRONTIER_MAGIC, hex(magic)
    record = 20 + state_size
    assert len(data) == 12 + count * record, (len(data), count, record)
    pcs = []
    for i in range(count):
        pc = struct.unpack_from("=I", data, 12 + i * record)[0]
        pcs.append(pc)
    return sorted(pcs)


def measure_child(command, output):
    start = time.monotonic()
    with open(output, "w") as out:
        process = subprocess.Popen(command, stdout=out, stderr=subprocess.STDOUT)
        _, status, usage = os.wait4(process.pid, 0)
        code = os.waitstatus_to_exitcode(status)
        process.returncode = code
    elapsed = time.monotonic() - start
    assert code == 0, pathlib.Path(output).read_text()[-4000:]
    return elapsed, usage.ru_maxrss


def throughput(exe, cd_fixture, root):
    times, rss, disk, new_bytes, missed, steps = [], [], [], [], 0, []
    for run in range(5):
        folder = root / ("throughput-%d" % run)
        folder.mkdir()
        command = [
            exe, "saturn", "explore", str(cd_fixture),
            "--no-sessions", "--attract-frames", "0", "--jobs", "8",
            "--max-total", "1000000", "--state-dir", str(folder / "state"),
            "--summary", str(folder / "summary.json"), "--cov", str(folder / "coverage.txt"),
        ]
        elapsed, maxrss = measure_child(command, folder / "out.txt")
        summary = read_summary(folder / "summary.json")
        classes = summary["classes"]
        new_bytes.append({
            "natural": classes["code-natural"], "forced": classes["code-forced"],
            "static": classes["code-static"], "data-read": classes["data-read"],
            "data-copied": classes["data-copied"],
        })
        size = sum(p.stat().st_size for p in folder.rglob("*") if p.is_file())
        times.append(elapsed)
        rss.append(maxrss)
        disk.append(size)
        missed += elapsed > 60.0
        steps.append(summary["counters"]["steps"])
    def med_range(values):
        return statistics.median(values), min(values), max(values)
    by_source = {
        key: med_range([row[key] for row in new_bytes])
        for key in sorted(new_bytes[0])
    }
    result = {
        "runs": 5, "jobs": 8, "steps": med_range(steps),
        "seconds": med_range(times), "rss_kb": med_range(rss), "disk_bytes": med_range(disk),
        "missed_60s": missed, "new_bytes_by_source": by_source,
    }
    print(json.dumps(result, sort_keys=True))
    return result


def main():
    exe, fixture, cd_fixture = sys.argv[1], pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3])
    do_throughput = "--throughput" in sys.argv[4:]
    with tempfile.TemporaryDirectory(prefix="saturn-c2-") as tmp:
        root = pathlib.Path(tmp)
        common = [
            "--load", LOAD, "--entry", LOAD,
            "--no-sessions", "--attract-frames", "0", "--no-closure", "--no-infer",
            "--no-spec", "--no-solve", "--no-index-replay", "--no-event-probes",
            "--jobs", "1", "--max-steps", "1000", "--frontier-raw",
        ]
        cont = root / "continuous"
        cont.mkdir()
        out = explore(exe, str(fixture), common,
                      ["--max-total", "1000", "--queue-max", "1000"], cont / "state",
                      cont / "summary.json", cont / "coverage.txt")
        cs = read_summary(cont / "summary.json")
        cf = cov_flags(cont / "coverage.txt")
        cst = starts(cs)
        assert cs["counters"]["steps"] == 17 and cs["counters"]["paths"] == 4, cs["counters"]
        assert cs["counters"]["forks"] == 3 and cs["counters"]["saturation"] == 0, cs["counters"]
        sp, left = spool_counts(out)
        assert sp == 0 and left == 0, (sp, left)

        # Fixed step budget, queue forced to one entry: the interrupted run keeps three
        # forced arms and the natural head in frontier.bin and spills the rest to disk.
        phase = root / "phase"
        phase.mkdir()
        pout = explore(exe, str(fixture), common,
                       ["--max-total", "6", "--queue-max", "1"], phase / "state",
                       phase / "summary.json", phase / "coverage.txt")
        ps = read_summary(phase / "summary.json")
        pf = cov_flags(phase / "coverage.txt")
        pst = starts(ps)
        p_resumed, p_saved = frontier_counts(pout)
        p_spooled, p_left = spool_counts(pout)
        assert (p_resumed, p_saved) == (0, 4), pout
        assert p_spooled >= 2 and p_left >= 1, (p_spooled, p_left)
        assert ps["counters"]["saturation"] >= 1 and ps["counters"]["pending_dropped"] == 0, ps["counters"]
        pending = frontier_pcs(phase / "state/frontier.bin")
        assert pending == [0x0600400c, 0x06004020, 0x06004040, 0x06004060], [hex(pc) for pc in pending]
        assert set(pf) <= set(cf) and pst <= cst
        missing = set(cf) - set(pf)
        assert missing, "the interrupted run still covers the whole fixture"

        # Same fixed budget without spool: the set of bytes and instruction heads is identical.
        phase_ram = root / "phase-ram"
        phase_ram.mkdir()
        ram_out = explore(exe, str(fixture), common,
                          ["--max-total", "6", "--queue-max", "1000"], phase_ram / "state",
                          phase_ram / "summary.json", phase_ram / "coverage.txt")
        ram_s = read_summary(phase_ram / "summary.json")
        assert cov_flags(phase_ram / "coverage.txt") == pf
        assert starts(ram_s) == pst
        assert spool_counts(ram_out)[0] == 0
        assert ram_s["counters"] == ps["counters"]

        # Resume drains every saved state and reaches the same sets as the continuous run.
        resume = root / "resume"
        resume.mkdir()
        # Resume reads phase/state in place and writes its outputs beside it.
        rout = explore(exe, str(fixture), common + ["--resume"],
                       ["--max-total", "1000", "--queue-max", "1"], phase / "state",
                       resume / "summary.json", resume / "coverage.txt")
        rs = read_summary(resume / "summary.json")
        r_resumed, r_saved = frontier_counts(rout)
        r_spooled, r_left = spool_counts(rout)
        assert (r_resumed, r_saved) == (4, 0), rout
        assert r_spooled >= 2 and r_left == 0, (r_spooled, r_left)
        assert cov_flags(resume / "coverage.txt") == cf
        assert starts(rs) == cst
        assert rs["counters"]["saturation"] == 0 and rs["counters"]["pending_dropped"] == 0, rs["counters"]

        # A complete run with the spool forced keeps the same final sets.
        full_spool = root / "full-spool"
        full_spool.mkdir()
        fsout = explore(exe, str(fixture), common,
                        ["--max-total", "1000", "--queue-max", "1"], full_spool / "state",
                        full_spool / "summary.json", full_spool / "coverage.txt")
        fss = read_summary(full_spool / "summary.json")
        fspooled, fsleft = spool_counts(fsout)
        assert fspooled >= 2 and fsleft == 0, (fspooled, fsleft)
        assert cov_flags(full_spool / "coverage.txt") == cf and starts(fss) == cst
        assert fss["counters"] == cs["counters"]

        # Unbounded mode keeps deferred work: forced spool is fully drained, no saturation.
        unbounded = root / "unbounded"
        unbounded.mkdir()
        uout = explore(exe, str(fixture), common,
                       ["--unbounded", "--max-total", "0", "--queue-max", "1"], unbounded / "state",
                       unbounded / "summary.json", unbounded / "coverage.txt")
        us = read_summary(unbounded / "summary.json")
        uspooled, usleft = spool_counts(uout)
        assert uspooled >= 2 and usleft == 0, (uspooled, usleft)
        assert cov_flags(unbounded / "coverage.txt") == cf and starts(us) == cst
        assert us["counters"]["saturation"] == 0 and us["counters"]["deferred"] == 0, us["counters"]
        assert us["counters"]["pending_dropped"] == 0

        print("saturn_c2: ok (continuous=%d bytes, bounded pending=%d, missing=%d, spool=%d, unbounded=%d)"
              % (len(cf), len(pending), len(missing), fspooled, uspooled))
        if do_throughput:
            throughput(exe, cd_fixture, root)


if __name__ == "__main__":
    main()
