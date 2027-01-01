"""Measure paired Linux instruction counts on retained F0c.1 and F0c.2 projects."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
from statistics import median, mean
import subprocess
import tempfile

from pico8_baseline import ROOT, WORK, digest
from pico8_capture import build
from pico8_compare import verify


def measure(out, folder, cases, phases):
    binaries = {}
    for mode in ("fast", "precise"):
        dest = out / folder.name / mode
        dest.mkdir(parents=True)
        binaries[mode] = build(dest, folder / mode / "game", None,
                               ROOT / "build/desync/libdsy4.a", instructions=True, phases=phases)
    results = []
    for case, frames, inputs, hashes in cases:
        runs = {mode: [] for mode in binaries}
        for repeat in range(3):
            for mode in list(binaries)[::(-1 if repeat % 2 else 1)]:
                exe = binaries[mode]
                ref = folder / mode / f"{case}-0.dsy"
                trace = exe.parent / "check.dsy"
                if not repeat and digest(ref) != hashes[mode]:
                    raise ValueError(f"changed reference {ref}")
                counts = exe.parent / f"{case}-{repeat}.txt"
                with counts.open("w") as log:
                    subprocess.run([exe, "-", trace, str(frames), inputs, "0"],
                                   check=True, stdout=log, timeout=300)
                verify(ROOT / "build/deepeel", ref, trace, frames)
                trace.unlink()
                rows = [list(map(int, line.split())) for line in counts.read_text().splitlines()]
                if len(rows) != frames or any(len(r) != (6 if phases else 4) or r[0] != i
                                               or sum(r[4:]) > r[1] or min(r) < 0
                                               or min(r[1:3]) <= 0
                                               or bool(r[3]) != (i % 10 == 0)
                                               for i, r in enumerate(rows, 1)):
                    raise ValueError(f"bad counters {counts}")
                if phases:
                    for r in rows:
                        r.append(r[1] - sum(r[4:]))
                runs[mode].append(rows)
        for mode, samples in runs.items():
            row = dict(cart=folder.name, case=case, mode=mode, frames=frames, inputs=inputs,
                       binary=digest(binaries[mode]), trace=hashes[mode])
            keys = ["total", "game", "audio", "gc"]
            if phases:
                keys.extend(["update", "draw", "other"])
            for i, key in enumerate(keys):
                values = [[r[i] if i else sum(r[1:4]) for r in run] for run in samples]
                averages = [mean(run) for run in values]
                typical = list(map(median, zip(*values)))
                row[key] = dict(mean=median(averages), spread=max(averages)-min(averages),
                                median=median(typical), peak=max(typical),
                                frame=typical.index(max(typical))+1, worst=max(map(max, values)))
            results.append(row)
    print(folder.name, len(results), flush=True)
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", nargs="+", type=Path)
    parser.add_argument("--phases", action="store_true", help="split game into update, draw and remainder")
    args = parser.parse_args()
    for key in list(os.environ):
        if key.startswith(("P8_", "DEEPEEL_DSY_")):
            del os.environ[key]
    jobs = {}
    for root in args.corpus:
        log = root / "results.jsonl"
        rows = ([json.loads(line) for line in log.read_text().splitlines()] if log.exists()
                else [row for p in sorted(root.glob("*/results.json")) for row in json.loads(p.read_text())])
        if not rows or any("error" in row for row in rows):
            parser.error(f"missing or failed corpus {root}")
        for row in rows:
            if row.get("mode") in ("fast", "precise") and "sha256" in row:
                cases = jobs.setdefault(root / str(row["index"]), {})
                key = row["case"], row["frames"], row["inputs"]
                cases.setdefault(key, {})[row["mode"]] = row["sha256"]
    if not jobs or len({p.name for p in jobs}) != len(jobs):
        parser.error("empty or duplicate project names")
    out = Path(tempfile.mkdtemp(prefix="cost.", dir=WORK))
    print(out, flush=True)
    with ThreadPoolExecutor(max_workers=8) as pool:
        tasks = [pool.submit(measure, out, p, [(*k, v) for k, v in cases.items()], args.phases)
                 for p, cases in jobs.items()]
        results = [r for t in tasks for r in t.result()]
    (out / "results.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
