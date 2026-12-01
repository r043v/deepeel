#!/usr/bin/env python3
"""Compare event timing from two deepeel desync runs."""

import argparse
from collections import Counter, defaultdict, deque
import csv
from itertools import groupby, zip_longest
from pathlib import Path
from statistics import median


def window(path, args):
    with path.open(newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            frame = int(row["frame"])
            if frame > args.last_frame:
                break
            if (frame >= args.first_frame and row["unit"] in args.unit and
                    args.first_line <= int(row["line"]) <= args.last_line and
                    (not args.address or int(row["pc"], 16) in args.address)):
                yield frame, row


def compare(reference, candidate, clocks_per_line, clock):
    # Repeated polling ops are only paired when the key occurs equally
    # often on both sides. Match by ordinal among those occurrences.
    def key(row):
        return tuple(row[field] for field in ("unit", "pc", "a", "x", "y", "sp"))

    refs = Counter(key(row) for row in reference)
    matches = defaultdict(deque)
    for index, row in enumerate(candidate):
        matches[key(row)].append((index, row))
    pairs = []
    for index, row in enumerate(reference):
        identity = key(row)
        other = matches[identity]
        if len(other) != refs[identity]:
            continue
        refs[identity] -= 1
        other_index, match = other.popleft()
        if row["op"] != match["op"] and "-1" not in (row["op"], match["op"]):
            continue
        offset = (int(match["line"]) - int(row["line"])) * clocks_per_line
        offset += int(match[clock]) - int(row[clock])
        pairs.append((index, other_index, row, offset))
    return pairs


def frames(path, args):
    for frame, rows in groupby(window(path, args), key=lambda item: item[0]):
        yield frame, [row for _, row in rows]


def describe(row):
    if row is None:
        return "(end of events)"
    fields = ("line", "unit", "cpu_clock", "apu_clock_or_credit",
              "pc", "op", "a", "x", "y", "sp", "out0", "out1", "out2", "out3")
    details = " ".join(f"{field}={row[field]}" for field in fields)
    if row.get("state"):
        details += " " + row["state"]
    return details


SEQUENCE_FIELDS = ("line", "unit", "cpu_clock", "apu_clock_or_credit",
                   "pc", "op", "a", "x", "y", "sp", "out0", "out1",
                   "out2", "out3", "state")


def sequence_field(name):
    if name in SEQUENCE_FIELDS:
        return name
    prefix, dot, key = name.partition(".")
    if prefix == "state" and dot and key.isidentifier():
        return name
    raise argparse.ArgumentTypeError(f"unknown timing field: {name}")


def sequence_value(row, field):
    if not field.startswith("state."):
        return row.get(field)
    key = field[6:] + "="
    for entry in (row.get("state") or "").split():
        if entry.startswith(key):
            return entry[len(key):]
    return None


def compare_sequence(frame, reference, candidate, fields):
    previous = None
    for ordinal, (a, b) in enumerate(zip_longest(reference, candidate), 1):
        if a is None or b is None or any(sequence_value(a, field) != sequence_value(b, field) for field in fields):
            print(f"f{frame}: first sequence difference at event {ordinal}")
            if previous:
                print(f"  preceding reference {describe(previous)}")
            print(f"  reference {describe(a)}")
            print(f"  candidate {describe(b)}")
            return
        previous = a


def compare_traces(args):
    groups = [frames(path, args) for path in (args.reference, args.candidate)]
    reference, candidate = [next(group, None) for group in groups]
    while reference or candidate:
        frame = min(item[0] for item in (reference, candidate) if item)
        a = reference[1] if reference and reference[0] == frame else []
        b = candidate[1] if candidate and candidate[0] == frame else []
        if args.sequence:
            compare_sequence(frame, a, b, args.sequence)
        elif args.cost_summary:
            compare_costs(frame, a, b, args)
        else:
            compare_offsets(frame, a, b, args)
        if reference and reference[0] == frame:
            reference = next(groups[0], None)
        if candidate and candidate[0] == frame:
            candidate = next(groups[1], None)


def compare_offsets(frame, a, b, args):
    pairs = compare(a, b, args.clocks_per_line, args.clock)
    counts = Counter(pair[-1] for pair in pairs)
    print(f"f{frame}: {len(pairs)} paired of {len(a)}/{len(b)}; "
          f"candidate-reference clocks {dict(counts.most_common(8))}")
    previous = None
    for index, other_index, row, offset in pairs:
        if previous:
            last_index, last_other_index, last_row, last_offset = previous
            change = offset - last_offset
            if (index == last_index + 1 and other_index == last_other_index + 1
                    and abs(change) >= args.min_change):
                print(f"  line {row['line']} after {last_row['pc']}: "
                      f"{last_offset:+d} -> {offset:+d} ({change:+d})")
        previous = (index, other_index, row, offset)


def compare_costs(frame, reference, candidate, args):
    pairs = compare(reference, candidate, args.clocks_per_line, args.clock)
    durations = defaultdict(list)
    for (i, j, row, offset), (next_i, next_j, next_row, next_offset) in zip(pairs, pairs[1:]):
        if next_i != i + 1 or next_j != j + 1:
            continue
        if row["line"] != next_row["line"] or candidate[j]["line"] != candidate[next_j]["line"]:
            continue
        durations[row["unit"], int(row["pc"], 16)].append(next_offset - offset)

    costs = [(unit, address, len(changes), median(changes))
             for (unit, address), changes in durations.items()]
    costs = [cost for cost in costs if abs(cost[3]) >= args.min_change]
    costs.sort(key=lambda cost: (-abs(cost[2] * cost[3]), cost[0], cost[1]))
    print(f"f{frame}: candidate-reference cost for adjacent paired events within one scanline")
    for unit, address, count, delta in costs:
        print(f"  {unit} {address:06x}: median {delta:+g}, {count} observations")


def show_events(args):
    for side, path in (("reference", args.reference), ("candidate", args.candidate)):
        for frame, row in window(path, args):
            print(f"{side} f{frame} {describe(row)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--unit", choices=("cpu", "smp", "read", "write"), action="append",
                        help="event class, repeatable (default: cpu)")
    parser.add_argument("--first-frame", type=int, default=1)
    parser.add_argument("--last-frame", type=int, default=0xffffffff)
    parser.add_argument("--first-line", type=int, default=0)
    parser.add_argument("--last-line", type=int, default=0xffffffff)
    display = parser.add_mutually_exclusive_group()
    display.add_argument("--events", action="store_true", help="print the selected events from both cores")
    display.add_argument("--sequence", metavar="FIELD", action="append", type=sequence_field,
                         help="show the first different event in each frame by ordinal, repeatable")
    display.add_argument("--cost-summary", action="store_true",
                         help="rank recurring cost differences by address for adjacent paired events")
    parser.add_argument("--address", type=lambda value: int(value, 0), action="append",
                        help="event address, repeatable")
    parser.add_argument("--clocks-per-line", type=int, default=1368)
    parser.add_argument("--clock", choices=("cpu_clock", "apu_clock_or_credit"), default="cpu_clock")
    parser.add_argument("--min-change", type=int, default=42)
    args = parser.parse_args()
    args.unit = set(args.unit or ["cpu"])
    args.address = set(args.address or [])
    if (args.min_change <= 0 or args.clocks_per_line <= 0 or
            not 1 <= args.first_frame <= args.last_frame or not 0 <= args.first_line <= args.last_line):
        parser.error("invalid timing range")
    try:
        (show_events if args.events else compare_traces)(args)
    except (OSError, KeyError, ValueError) as error:
        parser.exit(2, f"desync timing: {error}\n")


if __name__ == "__main__":
    main()
