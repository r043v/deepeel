"""Compare native P01 scenarios with and without site profiling."""
from pathlib import Path
import subprocess
import sys
import json
from collections import Counter, defaultdict

from pico8_baseline import INPUT, ROOT
from pico8_capture import build


def summarize(path):
    records = defaultdict(list)
    for line in path.read_text().splitlines():
        tag, *fields = line.split()
        records[tag].append(fields)
    rows = records["SITE"]
    lookups, collisions, outside, skipped, restored = map(int, records["TOTAL"][0])
    calls = list(map(int, records["CALLS"][0]))
    assert restored and len(calls) == 8
    for i, total in enumerate([lookups, collisions, *calls[:4]]):
        assert total == [outside, skipped, *calls[4:]][i] + sum(int(r[i+6]) for r in rows)
    declared, attributed = Counter(), Counter()
    for tag in ("GC", "ALLOC"):
        for scope, index, *values in records[tag]:
            kind = values.pop(0) if tag == "ALLOC" else ""
            for i, value in enumerate(values):
                counts = declared if scope == "total" else attributed
                counts[tag, kind, i] += int(value)
    assert declared == attributed
    gc = [declared["GC", "", i] for i in range(3)]
    assert sum(gc) == int(records["GC_COUNT"][0][0])
    paths = Counter()
    for index, name, hits in records["PATH"]:
        assert rows[int(index)][5] == hits
        paths[name] += int(hits)
    f4 = [r for r in rows if r[0] == "f4"]
    return dict(sites=len(rows), hits=sum(int(r[5]) for r in rows),
                functions=sum(r[2] == "0" and int(r[5]) > 0 for r in rows),
                emitted=sum(r[2] == "0" for r in rows),
                f4_lines=[int(f4[0][4]), int(f4[-1][4])] if f4 else [],
                f4_entries=sum(int(r[5]) for r in f4 if r[2] == "0"),
                f4_hits=sum(int(r[5]) for r in f4), lookups=lookups, collisions=collisions,
                calls=calls[:4], gc=gc, paths=paths,
                allocations=[sum(v for (tag, _, j), v in declared.items()
                                 if tag == "ALLOC" and j == i) for i in range(2)])


def capture(run):
    for game in ("celeste", "celeste_practice_mod", "mixed"):
        folder = run / (game + "-profile")
        folder.mkdir(exist_ok=True)
        for mode in ("base", "profile"):
            exe = build(folder, run / game, None, ROOT / "build/desync/libdsy4.a",
                        profile=mode == "profile")
            for case in (["varied", "held"] if game == "celeste" else ["varied"]):
                frames, buttons = (600, INPUT) if case == "varied" else (30000, "0:18:30000")
                prefix = folder / case
                with prefix.with_suffix("." + mode + ".log").open("w") as log:
                    subprocess.run([exe, "-", prefix.with_suffix("." + mode + ".dsy"),
                                    str(frames), buttons, "0"], stderr=log, check=True)
                if mode == "profile":
                    subprocess.run([ROOT / "build/deepeel", "desync", prefix.with_suffix(".base.dsy"),
                                    prefix.with_suffix(".profile.dsy")], check=True)


def report(run):
    results = {str(path.relative_to(run)): summarize(path)
               for path in sorted(run.glob("*-profile/*.profile.log"))}
    if len(results) != 4:
        raise ValueError("expected four P01 scenarios")
    (run / "profile.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    run = Path(sys.argv[1])
    capture(run)
    report(run)
