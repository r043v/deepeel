"""Measure Play-to-Play and Get Sector timing in Saturnus and deepeel logs."""

import argparse
import re
from itertools import groupby

COMMAND = re.compile(
    r"^(?:refcd f=(\d+)|cd#\d+) (1080|6100) ([\da-f]{4}) ([\da-f]{4}) ([\da-f]{4})\b"
)
FRAME = re.compile(r"\bframe=(\d+)\b")


def commands(lines):
    for number, line in enumerate(lines, 1):
        match = COMMAND.match(line)
        if match:
            frame, op, fad, mode, count = match.groups()
            if frame is None:
                stamp = FRAME.search(line)
                if not stamp:
                    raise ValueError(f"Missing frame number on line {number}")
                frame = stamp[1]
            yield int(frame), op, fad, mode, int(count, 16)


def intervals(lines):
    play = None
    for frame, op, fad, mode, count in commands(lines):
        if op == "1080":
            if play:
                yield (*play, frame - play[0], reads)
            play = frame, fad, mode, count
            reads = []
        elif play:
            reads.append((frame - play[0], count))
    if play:
        yield (*play, None, reads)


def pc_runs(lines, pc):
    """Combine both reference CPUs and split at frames without hits."""
    probe = re.compile(r"^(?:ref)?pchit frame=(\d+) .*?\b" + f"{pc:08x}" + r"=(\d+)\b")
    hits = {}
    for line in lines:
        match = probe.match(line)
        if match:
            frame, count = map(int, match.groups())
            hits[frame] = hits.get(frame, 0) + count
    if not hits:
        raise ValueError(f"No PCHIT data for {pc:08x}")
    frames = sorted(f for f in hits if hits[f])
    for _, run in groupby(enumerate(frames), key=lambda pair: pair[1] - pair[0]):
        active = [f for _, f in run]
        yield active[0], active[-1], sum(hits[f] for f in active), max(hits[f] for f in active)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+")
    parser.add_argument("--reads", action="store_true", help="show frame offsets and sector counts")
    parser.add_argument("--pc", type=lambda s: int(s, 16),
                        help="summarize consecutive active frames for a PCHIT address")
    args = parser.parse_args()
    for path in args.logs:
        print(path)
        if args.pc is not None:
            print("first last hits peak_per_frame")
            with open(path, errors="replace") as log:
                for run in pc_runs(log, args.pc):
                    print(*run)
            continue
        print("frame FAD CR3 CR4_decimal next reads sectors first last")
        with open(path, errors="replace") as log:
            for start, fad, mode, count, duration, reads in intervals(log):
                first, last = (reads[0][0], reads[-1][0]) if reads else ("-", "-")
                print(start, fad, mode, count, duration if duration is not None else "-",
                      len(reads), sum(n for _, n in reads), first, last)
                if args.reads and reads:
                    print("  ", " ".join(f"+{offset}/" + ",".join(str(n) for _, n in group)
                                         for offset, group in groupby(reads, key=lambda r: r[0])))


if __name__ == "__main__":
    main()
