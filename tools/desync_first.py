#!/usr/bin/env python3
"""First divergence between two deepeel timing traces, down to the bus cycle.

Both TSVs come from `deepeel desync run --timing-trace --timing-watch all`
(or from the native bsnes harness, tools/bsnes_native). Bus rows (read/write)
are compared as ordered streams: first the (address, value) content, then the
time of each access (frame, line, clock). Rows of a unit that only one side
produces (e.g. ROM reads, not hooked on the m0boy side) are skipped with
--common-only, which keeps only addresses seen by both sides.
"""
import argparse
import csv
import sys
from pathlib import Path


def load(path, kinds, first, last):
    rows = []
    with path.open(newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            frame = int(row["frame"])
            if frame > last:
                break
            if frame >= first and row["unit"] in kinds:
                rows.append((frame, int(row["line"]), int(row["cpu_clock"]), row["unit"],
                             int(row["pc"], 16), row["a"], row))
    return rows


def show(tag, row):
    if row is None:
        return f"  {tag}: (end of events)"
    frame, line, clock, unit, addr, value, _ = row
    return f"  {tag}: f{frame} line {line} clk {clock} {unit} {addr:06x} = {value}"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("reference", type=Path)
    p.add_argument("candidate", type=Path)
    p.add_argument("--unit", action="append", choices=("write", "read", "cpu"),
                   help="event class, repeatable (default: write)")
    p.add_argument("--first-frame", type=int, default=1)
    p.add_argument("--last-frame", type=int, default=0xffffffff)
    p.add_argument("--time-tolerance", type=int, default=-1,
                   help="also report the first access whose clock differs by more than this (default: off)")
    p.add_argument("--common-only", action="store_true",
                   help="drop addresses (low 16 bits of bus address) one side never produces")
    p.add_argument("--context", type=int, default=3)
    p.add_argument("--drift", type=int, default=0, metavar="N",
                   help="list the first N places where the candidate-reference time offset changes "
                        "(the event BEFORE each change is the one whose cost differs)")
    p.add_argument("--drift-min", type=int, default=2, help="smallest offset change reported by --drift")
    args = p.parse_args()
    kinds = set(args.unit or ["write"])
    a = load(args.reference, kinds, args.first_frame, args.last_frame)
    b = load(args.candidate, kinds, args.first_frame, args.last_frame)
    if args.common_only:
        common = {r[4] for r in a} & {r[4] for r in b}
        a = [r for r in a if r[4] in common]
        b = [r for r in b if r[4] in common]
    print(f"{len(a)} reference / {len(b)} candidate events")
    timing_hit = None
    if args.drift:
        shown, last = 0, None
        for i, (x, y) in enumerate(zip(a, b)):
            if (x[3], x[4], x[5]) != (y[3], y[4], y[5]):
                print(f"drift scan stops at the content difference (event {i})")
                break
            delta = (y[0] - x[0]) * 262 * 1364 + (y[1] - x[1]) * 1364 + y[2] - x[2]
            if last is not None and abs(delta - last) >= args.drift_min and i:
                print(f"offset {last:+d} -> {delta:+d} ({delta - last:+d}) after event {i - 1}:")
                print(show("ref   ", a[i - 1])); print(show("cand  ", b[i - 1]))
                shown += 1
                if shown >= args.drift:
                    break
            last = delta
    for i, (x, y) in enumerate(zip(a, b)):
        if (x[3], x[4], x[5]) != (y[3], y[4], y[5]):
            print(f"first CONTENT difference at event {i}")
            for k in range(max(0, i - args.context), i):
                print(show("both  ", a[k]))
            print(show("ref   ", x)); print(show("cand  ", y))
            for k in range(i + 1, min(len(a), len(b), i + 1 + args.context)):
                print(show("ref+  ", a[k])); print(show("cand+ ", b[k]))
            break
        if args.time_tolerance >= 0 and timing_hit is None:
            delta = (y[0] - x[0]) * 262 * 1364 + (y[1] - x[1]) * 1364 + y[2] - x[2]
            if abs(delta) > args.time_tolerance:
                timing_hit = (i, delta, x, y)
    else:
        if len(a) != len(b):
            n = min(len(a), len(b))
            print(f"streams agree for {n} events, then one ends")
            print(show("ref   ", a[n] if len(a) > n else None)); print(show("cand  ", b[n] if len(b) > n else None))
        else:
            print("streams identical in content")
    if timing_hit:
        i, delta, x, y = timing_hit
        print(f"first TIMING difference > {args.time_tolerance} clocks at event {i}: {delta:+d} master clocks")
        print(show("ref   ", x)); print(show("cand  ", y))
    return 0


if __name__ == "__main__":
    sys.exit(main())
