#!/usr/bin/env python3
"""Trim a CPU coverage interval while preserving a desync audible diagnostic.

The probe receives a PC regex as its last argument, writes the audible report
to stdout and exits zero even on a mismatch. Build or capture errors must fail.
"""
import argparse
import re
import subprocess
import sys


def trim(pcs, matches):
    # A translation change can mask another. Keep a witnessed failing interval
    # at every step and retry both ends after each successful reduction.
    if not matches(pcs):
        raise SystemExit("Initial interval does not reproduce the diagnostic")
    while True:
        size = len(pcs)
        for left in (False, True):
            lo, hi = 0, len(pcs)
            while hi - lo > 1:
                cut = (lo + hi) // 2
                candidate = pcs[cut:] if left else pcs[:-cut]
                if matches(candidate):
                    lo = cut
                else:
                    hi = cut
            if lo:
                pcs = pcs[lo:] if left else pcs[:-lo]
        if len(pcs) == size:
            return pcs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("coverage")
    parser.add_argument("selection", type=re.compile)
    parser.add_argument("diagnostic", type=re.compile)
    parser.add_argument("probe", nargs="+")
    args = parser.parse_args()
    with open(args.coverage) as source:
        pcs = sorted({row[4][1:] for row in map(str.split, source)
                      if len(row) >= 5 and re.fullmatch("@[0-9a-f]+", row[4])
                      and args.selection.search(row[4][1:])}, key=lambda pc: (int(pc, 16), pc))
    if not pcs:
        parser.error("Empty CPU selection")

    def pattern(group):
        return "^(" + "|".join(group) + ")$"

    cache = {}

    def matches(group):
        key = group[0], group[-1]
        if key not in cache:
            report = subprocess.check_output([*args.probe, pattern(group)], text=True)
            if "writes:" not in report:
                raise SystemExit("Missing audible report")
            cache[key] = bool(args.diagnostic.search(report))
            print(*key, len(group), cache[key], file=sys.stderr, flush=True)
        return cache[key]

    print(pattern(trim(pcs, matches)))


if __name__ == "__main__":
    main()
